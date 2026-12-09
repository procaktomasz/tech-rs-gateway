// SPDX-License-Identifier: MIT
#pragma once
#include "esphome/components/web_server_base/web_server_base.h"
#include "write_lock.h"
#include <cstdint>
#include <optional>
#include <string>

/** @brief HTTP adapter: serves owned snapshots and submits requests to ControllerService.
 * No model mutex or UART write is performed by this class. Responses are sent
 * after service methods have returned and released their internal locks.
 * Controller writes and MQTT settings require a password-unlocked browser session
 * (see tech_rs_gateway::WriteLock); without one the page is read-only.
 */
class DynamicMenuWeb : public AsyncWebHandler {
  public:
    /**
     * @brief Accesses the HTTP adapter.
     * @return Reference to the process-wide instance; do not delete it.
     */
    static DynamicMenuWeb& instance();
    /**
     * @brief Registers routes and creates the web request token once at startup.
     * @param write_password Password that unlocks changes; empty keeps the page read-only.
     */
    void start(const std::string& write_password);
    /**
     * @brief Checks whether the request path belongs to this adapter.
     * @param request Live server-owned request, not null.
     * @return true for a registered path; method validation occurs in handleRequest().
     */
    bool canHandle(AsyncWebServerRequest* request) const override;
    /**
     * @brief Serves an owned snapshot or stages a validated controller/settings request.
     * @param request Live server-owned request; ownership is not transferred.
     * @note Runs on the HTTP thread. Network responses are sent after service locks have been
     * released; no direct UART write occurs.
     */
    void handleRequest(AsyncWebServerRequest* request) override;

  private:
    std::string token_;
    tech_rs_gateway::WriteLock lock_;
    static void close_connection(AsyncWebServerRequest* request);
    static void reply(AsyncWebServerRequest* request, int code, const char* type,
                      const std::string& body = "");
    /// Reads a request body of 1..limit bytes; false when it is empty, too large or incomplete.
    static bool read_body(AsyncWebServerRequest* request, size_t limit, std::string& body);
    /// Request token and same-origin check (CSRF guard); not user authentication.
    bool guarded(AsyncWebServerRequest* request) const;
    /// Remaining unlock time of the request's session; touch restarts it for changes.
    std::optional<uint64_t> unlocked(AsyncWebServerRequest* request, bool touch);
    void handle_mqtt(AsyncWebServerRequest* request);
    void handle_unlock(AsyncWebServerRequest* request, bool open);
    void serve_assets(AsyncWebServerRequest* request);
};
