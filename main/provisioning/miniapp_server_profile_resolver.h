#ifndef MINIAPP_SERVER_PROFILE_RESOLVER_H_
#define MINIAPP_SERVER_PROFILE_RESOLVER_H_

#include "miniapp_server_profile_store.h"

class MiniappServerProfileResolver {
public:
    bool Apply(const MiniappServerProfile& profile) const;
    bool LoadAndApply(MiniappServerProfile* applied_profile = nullptr) const;
};

#endif  // MINIAPP_SERVER_PROFILE_RESOLVER_H_
