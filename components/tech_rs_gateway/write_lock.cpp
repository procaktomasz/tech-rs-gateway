// SPDX-License-Identifier: MIT
#include "write_lock.h"

namespace tech_rs_gateway {
namespace {
/// Compares the whole input, so the time taken does not reveal a matching prefix.
bool same(const std::string& given, const std::string& expected) {
    if (expected.empty()) {
        return false;
    }

    unsigned diff = given.size() ^ expected.size();

    for (size_t i = 0; i < given.size(); ++i) {
        diff |= static_cast<unsigned char>(given[i]) ^
                static_cast<unsigned char>(expected[i % expected.size()]);
    }

    return diff == 0;
}
} // namespace

void WriteLock::configure(const std::string& password) {
    std::lock_guard<std::mutex> guard(mutex_);
    password_ = password;
    slots_ = {};
    failures_ = 0;
    suspended_ = false;
}

bool WriteLock::enabled() const {
    std::lock_guard<std::mutex> guard(mutex_);
    return !password_.empty();
}

uint64_t WriteLock::suspension_left(uint64_t now) const {
    if (!suspended_ || now - suspended_at_ >= LOCKOUT_MS) {
        return 0;
    }

    return LOCKOUT_MS - (now - suspended_at_);
}

uint64_t WriteLock::retry_after(uint64_t now) const {
    std::lock_guard<std::mutex> guard(mutex_);
    return suspension_left(now);
}

WriteLock::Unlock WriteLock::unlock(const std::string& password, const std::string& session,
                                    uint64_t now) {
    std::lock_guard<std::mutex> guard(mutex_);

    if (password_.empty()) {
        return Unlock::Disabled;
    }

    if (suspension_left(now)) {
        return Unlock::LockedOut;
    }

    suspended_ = false;

    if (session.empty() || !same(password, password_)) {
        if (++failures_ >= MAX_FAILURES) {
            failures_ = 0;
            suspended_ = true;
            suspended_at_ = now;
        }

        return Unlock::Denied;
    }

    failures_ = 0;
    Slot* target = &slots_[0];

    for (auto& slot : slots_) {
        if (slot.id.empty() || now - slot.last >= IDLE_MS) {
            target = &slot;
            break;
        }

        if (slot.last < target->last) {
            target = &slot;
        }
    }

    target->id = session;
    target->last = now;
    return Unlock::Granted;
}

std::optional<uint64_t> WriteLock::remaining(const std::optional<std::string>& session,
                                             uint64_t now, bool touch) {
    std::lock_guard<std::mutex> guard(mutex_);

    if (!session || session->empty() || password_.empty()) {
        return std::nullopt;
    }

    for (auto& slot : slots_) {
        if (slot.id.empty()) {
            continue;
        }

        if (now - slot.last >= IDLE_MS) {
            slot.id.clear();
            continue;
        }

        if (same(*session, slot.id)) {
            if (touch) {
                slot.last = now;
            }

            return IDLE_MS - (now - slot.last);
        }
    }

    return std::nullopt;
}

void WriteLock::lock(const std::optional<std::string>& session) {
    std::lock_guard<std::mutex> guard(mutex_);

    if (!session || session->empty()) {
        return;
    }

    for (auto& slot : slots_) {
        if (!slot.id.empty() && same(*session, slot.id)) {
            slot.id.clear();
        }
    }
}
} // namespace tech_rs_gateway
