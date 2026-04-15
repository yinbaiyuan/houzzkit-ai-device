#include "miniapp_server_profile_resolver.h"

#include <algorithm>

#include "settings.h"
#include "system_info.h"

namespace {

std::string BuildDefaultClientId() {
    auto mac = SystemInfo::GetMacAddress();
    mac.erase(std::remove(mac.begin(), mac.end(), ':'), mac.end());
    return std::string(BOARD_NAME) + "-" + mac;
}

}  // namespace

bool MiniappServerProfileResolver::Apply(const MiniappServerProfile& profile) const {
    if (!profile.IsValid()) {
        return false;
    }

    Settings settings("mqtt", true);
    settings.SetString("endpoint", profile.endpoint);
    settings.SetString("client_id", profile.client_id.empty() ? BuildDefaultClientId()
                                                               : profile.client_id);
    settings.SetString("username", profile.username);
    settings.SetString("password", profile.password);
    settings.SetString("publish_topic", profile.publish_topic);
    settings.SetInt("keepalive", profile.keepalive);
    return true;
}

bool MiniappServerProfileResolver::LoadAndApply(MiniappServerProfile* applied_profile) const {
    MiniappServerProfileStore store;
    MiniappServerProfile profile;
    if (!store.Load(profile)) {
        return false;
    }

    if (!Apply(profile)) {
        return false;
    }

    if (applied_profile != nullptr) {
        *applied_profile = profile;
    }
    return true;
}
