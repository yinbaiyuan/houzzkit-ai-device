#ifndef MINIAPP_BOOTSTRAP_GATE_H_
#define MINIAPP_BOOTSTRAP_GATE_H_

#include "miniapp_server_profile_store.h"

class HouzzkitBleProvisioningCoordinator;

class MiniappBootstrapGate {
public:
    explicit MiniappBootstrapGate(const HouzzkitBleProvisioningCoordinator* coordinator);

    bool WaitForProfile(MiniappServerProfile* profile, int timeout_ms) const;

private:
    const HouzzkitBleProvisioningCoordinator* coordinator_ = nullptr;
};

#endif  // MINIAPP_BOOTSTRAP_GATE_H_
