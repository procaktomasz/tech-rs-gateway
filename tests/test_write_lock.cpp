// SPDX-License-Identifier: MIT
#include "../components/tech_rs_gateway/write_lock.h"
#include <cassert>
#include <iostream>
using namespace tech_rs_gateway;
using Unlock = WriteLock::Unlock;

int main() {
    WriteLock lock;
    const std::optional<std::string> none;
    // Without a configured password the page can never be unlocked.
    assert(!lock.enabled());
    assert(lock.unlock("", "s0", 0) == Unlock::Disabled);
    assert(lock.unlock("anything", "s0", 0) == Unlock::Disabled);
    assert(!lock.remaining(std::string("s0"), 0, false));

    lock.configure("secret");
    assert(lock.enabled());
    assert(lock.unlock("wrong", "s1", 1000) == Unlock::Denied);
    assert(lock.unlock("secretx", "s1", 1000) == Unlock::Denied);
    assert(lock.unlock("secre", "s1", 1000) == Unlock::Denied);
    assert(lock.unlock("", "s1", 1000) == Unlock::Denied);
    assert(lock.unlock("secret", "s1", 1000) == Unlock::Granted);
    assert(*lock.remaining(std::string("s1"), 1000, false) == WriteLock::IDLE_MS);
    assert(!lock.remaining(std::string("other"), 1000, false));
    assert(!lock.remaining(none, 1000, false));
    assert(!lock.remaining(std::string(""), 1000, false));

    // Reading does not extend the session; a change restarts the idle period.
    const uint64_t later = 1000 + WriteLock::IDLE_MS - 1;
    assert(*lock.remaining(std::string("s1"), later, false) == 1);
    assert(*lock.remaining(std::string("s1"), later, true) == WriteLock::IDLE_MS);
    assert(lock.remaining(std::string("s1"), later + WriteLock::IDLE_MS - 1, false));
    assert(!lock.remaining(std::string("s1"), later + WriteLock::IDLE_MS, false));

    // Explicit locking ends only the named session.
    assert(lock.unlock("secret", "s2", 2000000) == Unlock::Granted);
    assert(lock.unlock("secret", "s3", 2000000) == Unlock::Granted);
    lock.lock(std::string("s2"));
    lock.lock(none);
    assert(!lock.remaining(std::string("s2"), 2000000, false));
    assert(lock.remaining(std::string("s3"), 2000000, false));

    // Consecutive wrong passwords suspend unlocking, even with the right password.
    for (int n = 0; n < WriteLock::MAX_FAILURES; ++n) {
        assert(lock.unlock("bad", "s4", 3000000) == Unlock::Denied);
    }

    assert(lock.unlock("secret", "s4", 3000000) == Unlock::LockedOut);
    assert(lock.retry_after(3000000) == WriteLock::LOCKOUT_MS);
    assert(lock.retry_after(3000000 + WriteLock::LOCKOUT_MS) == 0);
    assert(lock.unlock("secret", "s4", 3000000 + WriteLock::LOCKOUT_MS) == Unlock::Granted);
    // A success resets the failure count.
    assert(lock.unlock("bad", "s5", 3000001 + WriteLock::LOCKOUT_MS) == Unlock::Denied);
    assert(lock.unlock("secret", "s5", 3000001 + WriteLock::LOCKOUT_MS) == Unlock::Granted);

    // When all slots are in use, a new unlock replaces the least recently used session.
    lock.configure("secret");

    for (size_t n = 0; n < WriteLock::SESSIONS; ++n) {
        assert(lock.unlock("secret", "a" + std::to_string(n), 4000000 + n) == Unlock::Granted);
    }

    assert(lock.remaining(std::string("a0"), 4000050, true));
    assert(lock.unlock("secret", "b", 4000100) == Unlock::Granted);
    assert(lock.remaining(std::string("a0"), 4000100, false));
    assert(!lock.remaining(std::string("a1"), 4000100, false));
    assert(lock.remaining(std::string("b"), 4000100, false));

    // Reconfiguring drops every session.
    lock.configure("new");
    assert(!lock.remaining(std::string("b"), 4000100, false));
    std::cout << "PASS: write lock sessions, idle expiry, lockout and capacity\n";
}
