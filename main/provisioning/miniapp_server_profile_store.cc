#include "miniapp_server_profile_store.h"

#include "settings.h"

namespace {

constexpr char kMiniappServerProfileNamespace[] = "miniapp_server_profile";

}  // namespace

bool MiniappServerProfile::IsValid() const {
    return enabled && protocol == "mqtt" && !endpoint.empty() && !publish_topic.empty();
}

bool MiniappServerProfileStore::Load(MiniappServerProfile& profile) const {
    Settings settings(kMiniappServerProfileNamespace);
    profile.enabled = settings.GetBool("enabled", false);
    profile.source = settings.GetString("source");
    profile.protocol = settings.GetString("protocol");
    profile.endpoint = settings.GetString("endpoint");
    profile.client_id = settings.GetString("client_id");
    profile.username = settings.GetString("username");
    profile.password = settings.GetString("password");
    profile.publish_topic = settings.GetString("publish_topic");
    profile.keepalive = settings.GetInt("keepalive", 240);
    return profile.IsValid();
}

bool MiniappServerProfileStore::Save(const MiniappServerProfile& profile) const {
    if (!profile.IsValid()) {
        return false;
    }

    Settings settings(kMiniappServerProfileNamespace, true);
    settings.SetBool("enabled", profile.enabled);
    settings.SetString("source", profile.source);
    settings.SetString("protocol", profile.protocol);
    settings.SetString("endpoint", profile.endpoint);
    settings.SetString("client_id", profile.client_id);
    settings.SetString("username", profile.username);
    settings.SetString("password", profile.password);
    settings.SetString("publish_topic", profile.publish_topic);
    settings.SetInt("keepalive", profile.keepalive);
    return true;
}

bool MiniappServerProfileStore::Clear() const {
    Settings settings(kMiniappServerProfileNamespace, true);
    settings.EraseAll();
    return true;
}

bool MiniappServerProfileStore::HasValidProfile() const {
    MiniappServerProfile profile;
    return Load(profile);
}
