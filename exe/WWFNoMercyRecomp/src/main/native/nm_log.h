// nm_log.h -- lightweight line builder for roster and match diagnostic messages.
#pragma once

#include <cstdarg>
#include <cstdint>
#include <cstdio>

void arcade_removal_text_native(const char* text);

namespace nm {

// Fixed-capacity line builder matching the removal_s / removal_num / removal_who / removal_say
// log format routed to arcade_removal_text_native.
struct RemovalLog {
    char buf[384]{};
    int len = 0;

    void s(const char* str) {
        if (!str) return;
        while (*str && len < static_cast<int>(sizeof(buf)) - 1) buf[len++] = *str++;
        buf[len] = '\0';
    }
    void num(std::int32_t v) {
        char tmp[16];
        std::snprintf(tmp, sizeof(tmp), "%d", static_cast<int>(v));
        s(tmp);
    }
    void who(std::uint32_t id) {
        char tmp[8];
        std::snprintf(tmp, sizeof(tmp), "@%04X", static_cast<unsigned>(id & 0xFFFFu));
        s(tmp);
    }
    void say() {
        buf[len] = '\0';
        arcade_removal_text_native(buf);
        len = 0;
        buf[0] = '\0';
    }
};

}  // namespace nm
