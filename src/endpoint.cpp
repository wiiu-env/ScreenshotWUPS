#include "direct.h"
#include <cstring>

namespace Discord {
static std::string trim(const std::string &s) {
    auto p = s.find_first_not_of(" \r\n\t");
    return p == std::string::npos ? "" : s.substr(p, s.find_last_not_of(" \r\n\t") - p + 1);
}
bool Endpoint::load(FILE *config) {
    path.clear();
    forward = false;
    log = false;
    reuse = true;
    jpegUploads = true;
    early = true;
    warmup = true;
    warmupSeconds = 30;
    gap = 500;
    bool upload = true;
    std::string section, destination = "default";
    char line[512];
    for (int pass = 0; pass < 2; ++pass) {
        if (fseek(config, 0, SEEK_SET)) return false;
        section.clear();
        while (fgets(line, sizeof(line), config)) {
            if (!strchr(line, '\n') && !feof(config)) return false;
            std::string s = trim(line);
            if (s.starts_with("\xef\xbb\xbf")) s.erase(0, 3);
            if (s.empty() || s[0] == ';' || s[0] == '#') continue;
            if (s.front() == '[' && s.back() == ']') {
                section = s.substr(1, s.size() - 2);
                continue;
            }
            auto eq = s.find('=');
            if (eq == std::string::npos) return false;
            auto key = trim(s.substr(0, eq)), value = trim(s.substr(eq+1));
            if (!pass && section == "server") {
                if (key == "default_destination") destination = value;
                if (key == "upload_screenshots") upload = value == "true";
                if (key == "sd_warmup") warmup = value == "true";
                if (key == "sd_warmup_delay") {
                    unsigned seconds = 0;
                    if (value.size() <= 3 && value.find_first_not_of("0123456789")==std::string::npos)
                        for (char c : value) seconds = seconds*10 + unsigned(c-'0');
                    warmupSeconds = seconds>=10 && seconds<=300 ? seconds : 30;
                }
                if (key == "early_upload") early = value == "true";
                if (key == "keep_logs") log = value == "true";
                if (key == "jpeg_uploads") jpegUploads = value == "true";
                if (key == "reuse_connection") reuse = value == "true";
                if (key == "forward_delay_ms" && (value == "250" || value == "500" || value == "1000"))
                    gap = value == "250" ? 250 : value == "500" ? 500 : 1000;
            }
            if (pass && section == "destinations" && key == destination) {
                const std::string prefix = "https://discord.com/api/webhooks/";
                if (!path.empty()) return false;
                if (value.size() == 36) {
                    bool nonzero = false;
                    for (size_t i=0; i<value.size(); ++i) {
                        if (i==8 || i==13 || i==18 || i==23) {
                            if (value[i] != '-') return false;
                        } else {
                            if (!strchr("0123456789abcdefABCDEF", value[i])) return false;
                            nonzero |= value[i] != '0';
                        }
                    }
                    if (!nonzero) return false;
                    forward = true;
                    path = "/upload/" + value + "/";
                    continue;
                }
                if (!value.starts_with(prefix)) return false;
                auto slash = value.find('/', prefix.size());
                if (slash == std::string::npos) return false;
                auto id = value.substr(prefix.size(), slash-prefix.size()), token = value.substr(slash+1);
                if (id.empty() || id.size()>20 || id.find_first_not_of("0123456789") != std::string::npos ||
                    token.empty() || token.size()>200 ||
                    token.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._") != std::string::npos)
                    return false;
                path = value.substr(strlen("https://discord.com")) + "?wait=true";
            }
        }
        if (ferror(config)) return false;
    }
    return upload && !destination.empty() && !path.empty();
}
}
