#ifndef TRANSPORT_MPI_UCX_SOCKET_H
#define TRANSPORT_MPI_UCX_SOCKET_H

#include <map>
#include <vector>
#include <string>

#include <cstdint>
#include <sys/uio.h>
#include <mpi.h>

namespace lseb {

// Message exchanged during the connection handshake
struct HandshakeMsg {
  int rank;
  char hostname[MPI_MAX_PROCESSOR_NAME];
};

class Socket {

  int m_peer_rank;
  uint32_t m_credits;
  std::string m_peer_hostname;

  struct PendingOp {
    MPI_Request request;
    size_t size;
  };

  std::map<void*, PendingOp> m_pending_send;
  std::map<void*, PendingOp> m_pending_recv;

 public:

  static const int DATA_TAG = 0;
  static const int HANDSHAKE_TAG = 0xFFFE;

  Socket(int peer_rank, uint32_t credits, std::string const& peer_hostname = "");
  Socket(Socket const& other) = delete;  // non construction-copyable
  Socket& operator=(Socket const&) = delete;  // non copyable
  ~Socket();

  void register_memory(void* buffer, size_t size);

  std::vector<iovec> poll_completed_send();
  std::vector<iovec> poll_completed_recv();

  void post_send(iovec const& iov);
  void post_recv(iovec const& iov);

  bool available_send();
  bool available_recv();

  std::vector<iovec> pending_send();
  std::vector<iovec> pending_recv();

  std::string peer_hostname();
};

}

#endif
