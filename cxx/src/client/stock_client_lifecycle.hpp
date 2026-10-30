#pragma once

#include "platform/posix/owned_fd.hpp"

#include <tmux_cxx/client/client_snapshot.hpp>
#include <tmux_cxx/identity.hpp>
#include <tmux_cxx/protocol/tmux/stock_connection_compatibility.hpp>
#include <tmux_cxx/terminal/terminal_snapshot.hpp>
#include <tmux_cxx/tmux_error.hpp>

#include <optional>

namespace tmux_cxx {
class Server;
enum class ClientDeparture;
/** @brief Translate accepted stock-connection lifetime into server-owned tmux client entities. */
class StockClientLifecycle {
  public:
    /** @brief Restore only a terminal activation introduced before attached session creation. */
    class AttachmentPreparation {
      public:
        /** @brief Restore an uncommitted activation while leaving prior terminal ownership intact.
         */
        ~AttachmentPreparation();
        /** @brief Transfer the restoration obligation without duplicating it. */
        AttachmentPreparation(AttachmentPreparation &&other) noexcept;
        /** @brief Prevent copying a terminal restoration obligation. */
        AttachmentPreparation(const AttachmentPreparation &) = delete;
        /** @brief Prevent replacing an outstanding terminal restoration obligation. */
        AttachmentPreparation &operator=(const AttachmentPreparation &) = delete;
        /** @brief Prevent move assignment from hiding a failed restoration. */
        AttachmentPreparation &operator=(AttachmentPreparation &&) = delete;
        /** @brief Restore an activation after creation fails, reporting terminal errors. */
        Result<void> restore();
        /** @brief Transfer successful terminal ownership to the attached client relationship. */
        void commit() noexcept;
        /** @brief Return validated program dimensions measured before attached creation. */
        terminal::CellSize initial_size() const noexcept { return initial_size_; }

      private:
        friend class StockClientLifecycle;
        /** @brief Borrow one synchronous creation scope and remember its new activation. */
        AttachmentPreparation(Server &server, ClientId client, bool restore,
                              terminal::CellSize initial_size) noexcept;
        Server &server_;  ///< Server outliving this synchronous preparation scope.
        ClientId client_; ///< Client whose terminal may require restoration.
        bool restore_;    ///< This preparation introduced an uncommitted activation.
        terminal::CellSize initial_size_; ///< Initial geometry captured before program spawning.
    };
    /** @brief Validate identification and terminal/control admission before creating a session. */
    static Result<AttachmentPreparation> prepare_attachment(Server &server, ClientId client);
    /** @brief Resume a live terminal attachment, remeasure it, and record session activity. */
    static Result<void> resume(Server &server, ClientId client);
    /** @brief Create an unidentified client for one accepted stock transport. */
    static Result<ClientId> accept(Server &server);
    /** @brief Complete identification by adopting validated ordinary-terminal routes. */
    static Result<void>
    identify_terminal(Server &server, ClientId client_id, posix::OwnedFd input,
                      posix::OwnedFd output,
                      protocol::tmux::StockConnectionCompatibility compatibility);
    /** @brief Complete identification for a command client without an attachable terminal. */
    static Result<void>
    identify_command(Server &server, ClientId client_id,
                     protocol::tmux::StockConnectionCompatibility compatibility);
    /** @brief Replace one identified stock client's mode report after a lifecycle transition. */
    static Result<void>
    update_stock_compatibility(Server &server, ClientId client_id,
                               protocol::tmux::StockConnectionCompatibility compatibility);
    /** @brief Restore the terminal before clearing attachment and retaining its departure cause. */
    static Result<ClientSnapshot> depart(Server &server, ClientId client, ClientDeparture cause);
    /** @brief Return a retained departure cause without changing the client relationship. */
    static std::optional<ClientDeparture> departure(const Server &server, ClientId client);
    /** @brief Report a stock detach request without changing its retained attachment. */
    static bool detach_requested(const Server &server, ClientId client);
    /** @brief Complete a stock request through native detachment while preserving its original
     * name.
     * @details Call after ready commands drain; restoration errors leave the request pending.
     */
    static Result<ClientSnapshot> complete_detach(Server &server, ClientId client);
    /** @brief End one client relationship and restore its terminal without destroying sessions. */
    static void disconnect(Server &server, ClientId client_id);

  private:
    /** @brief Restore a preparation's surviving terminal without affecting its session lifetime. */
    static Result<void> restore_preparation(Server &server, ClientId client);
};
} // namespace tmux_cxx
