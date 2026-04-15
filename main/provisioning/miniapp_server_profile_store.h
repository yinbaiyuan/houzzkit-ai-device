#ifndef MINIAPP_SERVER_PROFILE_STORE_H_
#define MINIAPP_SERVER_PROFILE_STORE_H_

#include <string>

struct MiniappServerProfile {
    bool enabled = false;
    std::string source;
    std::string protocol;
    std::string endpoint;
    std::string client_id;
    std::string username;
    std::string password;
    std::string publish_topic;
    int keepalive = 240;

    bool IsValid() const;
};

class MiniappServerProfileStore {
public:
    bool Load(MiniappServerProfile& profile) const;
    bool Save(const MiniappServerProfile& profile) const;
    bool Clear() const;
    bool HasValidProfile() const;
};

#endif  // MINIAPP_SERVER_PROFILE_STORE_H_
