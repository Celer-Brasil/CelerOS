#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include <string>
#include <string_view>
#include <functional>
#include "HttpResponse.h"
#include "esp_http_client.h"

/**
 * @file HttpClient.h
 * @brief Simplified HTTP client wrapper for esp_http_client.
 * 
 * Provides a clean C++ interface for making HTTP requests with
 * support for headers, TLS, timeouts, and callbacks.
 */

/**
 * @enum HttpMethod
 * @brief HTTP request methods.
 */
enum class HttpMethod {
    GET,
    POST,
    PUT,
    DELETE_,  // DELETE is a reserved word in some contexts
    HEAD,
    PATCH
};

/**
 * @struct HttpConfig
 * @brief Configuration for HttpClient.
 */
struct HttpConfig {
    uint32_t timeoutMs;         /**< Request timeout in milliseconds */
    uint32_t bufferSize;        /**< Receive buffer size */
    uint32_t bufferSizeTx;      /**< Transmit buffer size */
    bool followRedirects;       /**< Follow HTTP redirects */
    uint8_t maxRedirects;       /**< Maximum redirects to follow */
    bool keepAlive;             /**< Use HTTP keep-alive */

    HttpConfig() :
        timeoutMs(10000),
        bufferSize(1024),
        bufferSizeTx(1024),
        followRedirects(true),
        maxRedirects(5),
        keepAlive(false) {}
};

/**
 * @typedef ProgressCallback
 * @brief Callback for download/upload progress.
 * @param bytesTransferred Bytes transferred so far.
 * @param totalBytes Total bytes (-1 if unknown).
 */
using ProgressCallback = std::function<void(int64_t bytesTransferred, int64_t totalBytes)>;

/**
 * @typedef BodySink
 * @brief Consumer of the response body, chunk by chunk (replaces the
 *        in-memory HttpResponse::body for that request).
 * @return false to give up (e.g. out of memory): the request then fails
 *         with ESP_ERR_NO_MEM instead of aborting on a std::string growth.
 */
using BodySink = std::function<bool(const char* data, size_t len)>;

/**
 * @class HttpClient
 * @brief HTTP client for making web requests.
 * 
 * Usage:
 * @code
 * HttpClient http;
 * 
 * // Simple GET
 * HttpResponse resp = http.get("https://api.example.com/data");
 * if (resp.isOk()) {
 *     ESP_LOGI(TAG, "Body: %s", resp.body.c_str());
 * }
 * 
 * // POST with JSON
 * http.setHeader("Content-Type", "application/json");
 * resp = http.post("https://api.com/submit", "{\"key\":\"value\"}");
 * 
 * // With authentication
 * http.setHeader("Authorization", "Bearer my-token");
 * resp = http.get("https://api.com/protected");
 * @endcode
 */
class HttpClient {
public:
    /**
     * @brief Constructor with default configuration.
     */
    HttpClient();

    /**
     * @brief Constructor with custom configuration.
     * @param config HttpConfig structure.
     */
    explicit HttpClient(const HttpConfig& config);

    /**
     * @brief Destructor.
     */
    ~HttpClient();

    // Prevent copying
    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;

    // ========== Configuration ==========

    /**
     * @brief Set request timeout.
     * @param timeoutMs Timeout in milliseconds.
     * @return Reference to this for chaining.
     */
    HttpClient& setTimeout(uint32_t timeoutMs);

    /**
     * @brief Set the receive buffer size.
     *
     * Bigger buffers mean fewer progress callbacks per download (the
     * callback fires once per received chunk). Applies to the next request.
     * @param bytes Buffer size in bytes (default 1024).
     * @return Reference to this for chaining.
     */
    HttpClient& setBufferSize(uint32_t bytes);

    /**
     * @brief Set the transmit buffer size (upload path).
     * @param bytes Buffer size in bytes (default 1024).
     * @return Reference to this for chaining.
     */
    HttpClient& setBufferSizeTx(uint32_t bytes);

    /**
     * @brief Set a request header.
     *
     * Tabela fixa (kMaxHeaders entradas, sem alocacao de no por header —
     * em placa sem PSRAM um map::operator[] que falha aborta o aparelho).
     * Cabecalho de mesmo nome e sobrescrito; tabela cheia loga aviso e
     * ignora o pedido.
     * @param name Header name.
     * @param value Header value.
     * @return Reference to this for chaining.
     */
    HttpClient& setHeader(const std::string& name, const std::string& value);

    /**
     * @brief Remove a request header.
     * @param name Header name to remove.
     * @return Reference to this for chaining.
     */
    HttpClient& removeHeader(const std::string& name);

    /**
     * @brief Clear all custom headers.
     * @return Reference to this for chaining.
     */
    HttpClient& clearHeaders();

    /**
     * @brief Set TLS certificate (PEM format).
     * @param certPem Certificate string.
     * @return Reference to this for chaining.
     */
    HttpClient& setCertPEM(const std::string& certPem);

    /**
     * @brief Set TLS certificate from embedded binary.
     * @param certStart Start of certificate data.
     * @param certEnd End of certificate data.
     * @return Reference to this for chaining.
     */
    HttpClient& setCertPEM(const uint8_t* certStart, const uint8_t* certEnd);

    /**
     * @brief Set Basic authentication.
     * @param username Username.
     * @param password Password.
     * @return Reference to this for chaining.
     */
    HttpClient& setBasicAuth(const std::string& username, const std::string& password);

    /**
     * @brief Set Bearer token authentication.
     * @param token Bearer token.
     * @return Reference to this for chaining.
     */
    HttpClient& setBearerAuth(const std::string& token);

    /**
     * @brief Set progress callback.
     * @param callback Progress callback function.
     * @return Reference to this for chaining.
     */
    HttpClient& setProgressCallback(ProgressCallback callback);

    /**
     * @brief Stream the response body to a sink instead of HttpResponse::body.
     *
     * Without exceptions, a std::string that cannot grow aborts the device;
     * a sink backed by malloc/realloc can fail cleanly (low-RAM boards).
     * @param sink Body consumer (empty = back to HttpResponse::body).
     * @return Reference to this for chaining.
     */
    HttpClient& setBodySink(BodySink sink);

    /** @brief Content-Length da resposta em curso (-1 = desconhecido); valido dentro do sink. */
    int64_t contentLength() const { return _contentLength; }

    /**
     * @brief One-shot callback with the response status, right before the
     *        first body byte reaches the sink/body.
     *
     * Lets a BodySink decide per-response what to do with the bytes (e.g.
     * AI.speak only live-plays the PCM when the status is 2xx; an error
     * body is JSON and must not touch the speaker). Skipped for interim
     * (redirect/401-retry) responses.
     */
    HttpClient& setOnStatus(std::function<void(int statusCode, int64_t contentLength)> cb);

    /**
     * @brief Keep the esp_http_client handle (and its TLS connection) alive
     *        between requests on this HttpClient.
     *
     * Default off: the handle is created and destroyed per request, as
     * always. With it on, a sequential request to the same host skips
     * DNS+TCP+TLS (seconds on this chip); a different host reconnects
     * transparently, and a stale idle connection (closed by the server)
     * fails once and is retried fresh. The handle holds its buffers/TLS
     * context in RAM until the next request or the destructor — use it
     * from a single task (the AI worker) on boards with RAM to spare.
     */
    HttpClient& setKeepHandle(bool on);

    /**
     * @brief Get current configuration.
     * @return HttpConfig structure.
     */
    const HttpConfig& getConfig() const { return _config; }

    // ========== HTTP Methods ==========

    /**
     * @brief Perform GET request.
     * @param url Request URL.
     * @return HttpResponse with result.
     */
    HttpResponse get(const std::string& url);

    /**
     * @brief Perform POST request.
     * @param url Request URL.
     * @param body Request body.
     * @param contentType Content-Type header (default: application/x-www-form-urlencoded).
     * @return HttpResponse with result.
     */
    HttpResponse post(const std::string& url, 
                      std::string_view body = "",
                      const std::string& contentType = "application/x-www-form-urlencoded");

    /**
     * @brief Perform POST request with JSON.
     * @param url Request URL.
     * @param json JSON body string.
     * @return HttpResponse with result.
     */
    HttpResponse postJson(const std::string& url, std::string_view json);

    /**
     * @brief Perform PUT request.
     * @param url Request URL.
     * @param body Request body.
     * @param contentType Content-Type header.
     * @return HttpResponse with result.
     */
    HttpResponse put(const std::string& url,
                     std::string_view body = "",
                     const std::string& contentType = "application/x-www-form-urlencoded");

    /**
     * @brief Perform DELETE request.
     * @param url Request URL.
     * @return HttpResponse with result.
     */
    HttpResponse del(const std::string& url);

    /**
     * @brief Perform HEAD request (get headers only).
     * @param url Request URL.
     * @return HttpResponse with headers (no body).
     */
    HttpResponse head(const std::string& url);

    /**
     * @brief Perform PATCH request.
     * @param url Request URL.
     * @param body Request body.
     * @param contentType Content-Type header.
     * @return HttpResponse with result.
     */
    HttpResponse patch(const std::string& url,
                       std::string_view body = "",
                       const std::string& contentType = "application/json");

    /**
     * @brief Perform generic request.
     * @param method HTTP method.
     * @param url Request URL.
     * @param body Request body (for POST, PUT, PATCH).
     * @return HttpResponse with result.
     */
    HttpResponse request(HttpMethod method, const std::string& url, 
                         std::string_view body = "");

    /**
     * @brief Download a URL to a file, streaming (low memory footprint).
     *
     * Uses the same config (timeout, redirects, TLS, auth) as the other
     * methods. The body is NOT buffered in RAM: HTTP_EVENT_ON_DATA chunks are
     * written straight to the file. Fires the progress callback with
     * (bytesTransferred, totalBytes). On failure the partial file is removed
     * and success=false.
     *
     * @param url Source URL.
     * @param filePath Destination VFS path (e.g. "/local/tmp/app.js").
     * @return HttpResponse (body empty; statusCode/contentLength valid).
     */
    HttpResponse downloadToFile(const std::string& url, const std::string& filePath);

    // Sem eventos onComplete/onError: ninguem nunca assinou nenhum dos dois
    // (uso sincrono pelo retorno de performRequest/downloadToFile; progresso
    // e status vao por setProgressCallback/setOnStatus).

private:
    /**
     * @brief Internal request implementation.
     */
    HttpResponse performRequest(HttpMethod method, 
                                const std::string& url,
                                std::string_view body);

    /**
     * @brief HTTP event handler callback.
     */
    static int eventHandler(esp_http_client_event_t* evt);
    static int dlFileEventHandler(esp_http_client_event_t* evt);

    /**
     * @brief Config base do esp_http_client comum a performRequest e
     *        downloadToFile (timeout, buffers, redirects, keep-alive, TLS e
     *        basic auth); so o event_handler muda entre os dois fluxos.
     */
    esp_http_client_config_t baseConfig(const std::string& url,
                                        http_event_handle_cb handler);

    /**
     * @brief Header Content-Length -> _contentLength: tamanho conhecido, o
     *        corpo cresce uma vez so; um redirect reescreve com o valor da
     *        resposta final.
     */
    static void applyContentLength(HttpClient* self, const char* key, const char* value);

    /**
     * @brief Resposta intermediaria que o esp_http_client_perform descarta
     * (redirect seguido, 401 com retry de auth): o corpo dela tambem chega
     * em HTTP_EVENT_ON_DATA e nao pode ir para o corpo/arquivo final.
     */
    bool interimResponse(esp_http_client_handle_t client) const;

    /**
     * @brief Convert HttpMethod to esp_http_client method.
     */
    static int toEspMethod(HttpMethod method);

    HttpConfig _config;

    // Headers do pedido: capacidade fixa em vez de std::map (cada
    // map::operator[] alocava um no por header em CADA pedido; sem PSRAM a
    // alocacao falhada aborta — classe de erro proibida no firmware)
    static constexpr size_t kMaxHeaders = 8;
    struct HeaderEntry {
        std::string name;
        std::string value;
    };
    HeaderEntry _headers[kMaxHeaders];
    size_t _headerCount;

    std::string _certPem;
    std::string _username;
    std::string _password;
    ProgressCallback _progressCallback;
    BodySink _bodySink;
    std::function<void(int, int64_t)> _onStatus;  // status+Content-Length, 1x antes do corpo
    bool _statusSeen = false;

    // Handle persistente (setKeepHandle): reuso de conexao TLS entre pedidos
    bool _keepHandle = false;
    esp_http_client_handle_t _handle = nullptr;

    // For event handler
    std::string* _responseBody;
    int64_t _contentLength;
    bool _bodyOom = false;          // corpo nao coube na RAM: resposta vira erro
    size_t _sinkBytes = 0;          // bytes entregues ao BodySink (log)
    int64_t _t0 = 0;                // inicio do pedido (esp_timer, us)
    uint32_t _connectMs = 0;        // marcos de latencia (HttpResponse)
    uint32_t _firstByteMs = 0;

    // For downloadToFile
    void* _dlFile = nullptr;        // FILE* em curso
    int64_t _dlReceived = 0;
    bool _dlWriteErr = false;       // fwrite curto (disco cheio): download falha

    static constexpr const char* TAG = "HttpClient";
};

#endif // HTTP_CLIENT_H
