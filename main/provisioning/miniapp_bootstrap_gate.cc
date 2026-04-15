#include "miniapp_bootstrap_gate.h"

#include "houzzkit_ble_provisioning_coordinator.h"

MiniappBootstrapGate::MiniappBootstrapGate(
    const HouzzkitBleProvisioningCoordinator* coordinator)
    : coordinator_(coordinator) {}

bool MiniappBootstrapGate::WaitForProfile(MiniappServerProfile* profile, int timeout_ms) const {
    if (profile == nullptr) {
        return false;
    }

    MiniappServerProfileStore store;
    if (store.Load(*profile)) {
        return true;
    }

    if (coordinator_ == nullptr || !coordinator_->HasPendingProvisioningSession()) {
        return false;
    }

    if (!coordinator_->WaitForServerProfile(timeout_ms)) {
        return false;
    }

    return store.Load(*profile);
}
