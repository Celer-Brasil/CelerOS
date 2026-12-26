#pragma once
// NVS em memoria: so o que o NetworkCredentialStore usa.
#include <map>
#include <sstream>
#include <string>
#include "CommonErrorCodes.h"

class NVS {
public:
    static std::map<std::string, std::string>& data() {
        static std::map<std::string, std::string> d;
        return d;
    }
    static ErrorCode initialize() { return CommonErrorCodes::None; }
    static ErrorCode eraseKey(const std::string& ns, const std::string& key) {
        data().erase(ns + "/" + key);
        return CommonErrorCodes::None;
    }
    template <typename T>
    static ErrorCode storeValue(const std::string& ns, const std::string& key, const T& v, bool) {
        if constexpr (std::is_same_v<T, std::string>) data()[ns + "/" + key] = v;
        else data()[ns + "/" + key] = std::to_string((long long)v);
        return CommonErrorCodes::None;
    }
    template <typename T>
    static ErrorCode readValue(const std::string& ns, const std::string& key, T& v) {
        auto it = data().find(ns + "/" + key);
        if (it == data().end()) return CommonErrorCodes::FileNotFound;
        if constexpr (std::is_same_v<T, std::string>) v = it->second;
        else v = (T)std::stoll(it->second);
        return CommonErrorCodes::None;
    }
};
