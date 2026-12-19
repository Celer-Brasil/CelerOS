#pragma once
#include <driver/i2c_master.h>
#include <esp_codec_dev_defaults.h>
#include <esp_rom_sys.h>
#include <ctime>

namespace Guition {
static i2c_master_dev_handle_t rtc;
static const audio_codec_if_t* codec;

// O GT911 abre o I2C0. Reusar o driver dele permite a leitura de toque
// em paralelo ao relogio e a mudanca de taxa do ES8389.
static void initBusDevices() {
    i2c_master_bus_handle_t bus = nullptr;
    if (i2c_master_get_bus_handle(0, &bus) != ESP_OK) return;
    i2c_device_config_t dev = {};
    dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev.device_address = 0x32;
    dev.scl_speed_hz = 100000;
    if (i2c_master_probe(bus, dev.device_address, 30) == ESP_OK)
        ESP_ERROR_CHECK_WITHOUT_ABORT(i2c_master_bus_add_device(bus, &dev, &rtc));

    audio_codec_i2c_cfg_t ctrl = {};
    ctrl.bus_handle = bus;
    ctrl.addr = ES8389_CODEC_DEFAULT_ADDR;  // endereco de 8 bits
    ctrl.clock_speed_hz = 400000;
    if (i2c_master_probe(bus, ctrl.addr >> 1, 30) == ESP_OK) {
        es8389_codec_cfg_t c = {};
        c.ctrl_if = audio_codec_new_i2c_ctrl(&ctrl);
        c.codec_mode = ESP_CODEC_DEV_WORK_MODE_BOTH;
        c.pa_pin = -1;  // o BoardIO ja comanda o PA
        c.no_dac_ref = true;  // BCLK = 32 x Fs, sem slot de referencia
        if (c.ctrl_if) {
            codec = es8389_codec_new(&c);
            if (!codec) audio_codec_delete_ctrl_if(c.ctrl_if);
        }
    }
    ESP_LOGI("guition", "RTC RX8025=%d codec ES8389=%d", rtc != nullptr, codec != nullptr);
}

static bool audioOn(uint32_t rate) {
    if (!codec) return false;
    esp_codec_dev_sample_info_t fs = {};
    fs.sample_rate = rate;
    fs.bits_per_sample = 16;
    fs.channel = 2;
    if (codec->set_fs(codec, &fs) || codec->enable(codec, true) ||
        codec->set_vol(codec, -12.0f) || codec->set_mic_gain(codec, 24.0f)) {
        codec->enable(codec, false);
        return false;
    }
    return true;
}

static void audioOff() {
    if (codec) codec->enable(codec, false);
}

// RX8025: respeitar o intervalo minimo entre STOP e START.
static bool readReg(uint8_t cmd, uint8_t* data, size_t len) {
    if (!rtc) return false;
    auto err = i2c_master_transmit_receive(rtc, &cmd, 1, data, len, 40);
    esp_rom_delay_us(100);
    return err == ESP_OK;
}

static bool writeReg(const uint8_t* data, size_t len) {
    auto err = i2c_master_transmit(rtc, data, len, 40);
    esp_rom_delay_us(100);
    return err == ESP_OK;
}

// O exemplo da Guition usa o indice no nibble alto (RX8025). A placa
// de bancada responde FF/FF nesse endereco e usa o mapa linear (RX8025T).
static bool rtcControl(bool& linear, uint8_t (&ctrl)[2]) {
    if (!readReg(0xe0, ctrl, 2)) return false;
    linear = ctrl[0] == 0xff && ctrl[1] == 0xff;
    return !linear || (readReg(0x0e, ctrl, 2) && !(ctrl[0] & 0xc0));
}

static bool readRtc(tm& t) {
    uint8_t ctrl[2], d[7];
    bool linear;
    if (!rtcControl(linear, ctrl)) return false;
    if (linear) {
        if ((ctrl[0] & 2) || (ctrl[1] & 1)) return false;  // VLF ou RESET
    } else if (!(ctrl[0] & 0x20) || (ctrl[1] & 0x70) != 0x20) return false;
    if (!readReg(0, d, 7)) return false;
    d[0] &= 0x7f;
    d[1] &= 0x7f;
    d[2] &= 0x3f;
    d[3] = 0;  // dia da semana calculado por mktime
    d[4] &= 0x3f;
    d[5] &= 0x1f;
    for (auto& v : d) {
        if ((v & 15) > 9 || (v >> 4) > 9) return false;
        v = (v >> 4) * 10 + (v & 15);
    }
    if (d[0] > 59 || d[1] > 59 || d[2] > 23 || !d[4] || d[4] > 31 ||
        !d[5] || d[5] > 12 || d[6] < 20) return false;
    t = {};
    t.tm_sec = d[0];
    t.tm_min = d[1];
    t.tm_hour = d[2];
    t.tm_mday = d[4];
    t.tm_mon = d[5] - 1;
    t.tm_year = d[6] + 100;
    t.tm_isdst = -1;
    return true;
}

static bool writeRtc(const tm& t) {
    uint8_t ctrl[2];
    bool linear;
    if (t.tm_year < 120 || t.tm_year > 199 || t.tm_wday < 0 || t.tm_wday > 6 ||
        !rtcControl(linear, ctrl)) return false;
    const auto bcd = [](int n) { return uint8_t((n / 10) * 16 + n % 10); };
    const uint8_t mode[] = {uint8_t(linear ? 0x0f : 0xe0),
                            uint8_t(linear ? (ctrl[1] & 0xf8) : ((ctrl[0] & ~8) | 0x20))};
    const uint8_t day = linear ? (1U << t.tm_wday) : t.tm_wday;
    const uint8_t date[] = {0, bcd(t.tm_sec), bcd(t.tm_min), bcd(t.tm_hour), day,
                            bcd(t.tm_mday), bcd(t.tm_mon+1), bcd(t.tm_year-100)};
    const uint8_t status[] = {uint8_t(linear ? 0x0e : 0xf0),
                              uint8_t(linear ? (ctrl[0] & 0x38) : ((ctrl[1] & ~0x50) | 0x20))};
    return writeReg(mode, sizeof(mode)) && writeReg(date, sizeof(date)) && writeReg(status, sizeof(status));
}
}
