#include "transport/mpi_ucx/connector.h"

#include <cstring>

#include "common/exception.h"

namespace lseb {

Connector::Connector(int credits)
    : m_credits(credits) {
}

std::unique_ptr<Socket> Connector::connect(
    std::string const& hostname,
    std::string const& port) {

  // In MPI_UCX mode, the port field encodes the target MPI rank
  int peer_rank = std::stoi(port);

  // Send handshake message to the target BU
  HandshakeMsg msg;
  memset(&msg, 0, sizeof(msg));
  MPI_Comm_rank(MPI_COMM_WORLD, &msg.rank);
  int name_len;
  MPI_Get_processor_name(msg.hostname, &name_len);

  int ret = MPI_Send(
      &msg,
      sizeof(HandshakeMsg),
      MPI_BYTE,
      peer_rank,
      Socket::HANDSHAKE_TAG,
      MPI_COMM_WORLD);

  if (ret != MPI_SUCCESS) {
    throw exception::connector::generic_error(
        "Error on MPI_Send during handshake connect");
  }

  // Receive handshake acknowledgment from the target BU
  HandshakeMsg ack;
  memset(&ack, 0, sizeof(ack));
  MPI_Status status;

  ret = MPI_Recv(
      &ack,
      sizeof(HandshakeMsg),
      MPI_BYTE,
      peer_rank,
      Socket::HANDSHAKE_TAG,
      MPI_COMM_WORLD,
      &status);

  if (ret != MPI_SUCCESS) {
    throw exception::connector::generic_error(
        "Error on MPI_Recv during handshake ack");
  }

  // Use the hostname passed as parameter (more reliable than exchanged name)
  std::unique_ptr<Socket> socket_ptr(
      new Socket(peer_rank, m_credits, hostname));
  return socket_ptr;
}

}
