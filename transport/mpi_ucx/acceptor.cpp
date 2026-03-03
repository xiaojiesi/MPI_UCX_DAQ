#include "transport/mpi_ucx/acceptor.h"

#include <cstring>

#include "common/exception.h"

namespace lseb {

Acceptor::Acceptor(int credits)
    : m_credits(credits) {
}

void Acceptor::listen(std::string const& hostname, std::string const& port) {
  // No-op for MPI+UCX: all processes are already interconnected via MPI.
  // The hostname and port are not used for actual listening.
  (void)hostname;
  (void)port;
}

std::unique_ptr<Socket> Acceptor::accept() {
  // Receive a handshake message from any connecting peer (RU)
  HandshakeMsg msg;
  memset(&msg, 0, sizeof(msg));
  MPI_Status status;

  int ret = MPI_Recv(
      &msg,
      sizeof(HandshakeMsg),
      MPI_BYTE,
      MPI_ANY_SOURCE,
      Socket::HANDSHAKE_TAG,
      MPI_COMM_WORLD,
      &status);

  if (ret != MPI_SUCCESS) {
    throw exception::acceptor::generic_error(
        "Error on MPI_Recv during handshake accept");
  }

  int peer_rank = msg.rank;
  std::string peer_hostname(msg.hostname);

  // Send handshake acknowledgment back to the connecting peer
  HandshakeMsg ack;
  memset(&ack, 0, sizeof(ack));
  MPI_Comm_rank(MPI_COMM_WORLD, &ack.rank);
  int name_len;
  MPI_Get_processor_name(ack.hostname, &name_len);

  ret = MPI_Send(
      &ack,
      sizeof(HandshakeMsg),
      MPI_BYTE,
      peer_rank,
      Socket::HANDSHAKE_TAG,
      MPI_COMM_WORLD);

  if (ret != MPI_SUCCESS) {
    throw exception::acceptor::generic_error(
        "Error on MPI_Send during handshake ack");
  }

  std::unique_ptr<Socket> socket_ptr(
      new Socket(peer_rank, m_credits, peer_hostname));
  return socket_ptr;
}

}
