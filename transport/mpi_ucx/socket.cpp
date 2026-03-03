#include "transport/mpi_ucx/socket.h"

#include "common/exception.h"

namespace lseb {

Socket::Socket(int peer_rank, uint32_t credits, std::string const& peer_hostname)
    : m_peer_rank(peer_rank),
      m_credits(credits),
      m_peer_hostname(peer_hostname) {
}

Socket::~Socket() {
  // Check if MPI is still active before cleaning up
  int finalized = 0;
  MPI_Finalized(&finalized);
  if (!finalized) {
    for (auto& pair : m_pending_send) {
      MPI_Cancel(&pair.second.request);
      MPI_Wait(&pair.second.request, MPI_STATUS_IGNORE);
    }
    for (auto& pair : m_pending_recv) {
      MPI_Cancel(&pair.second.request);
      MPI_Wait(&pair.second.request, MPI_STATUS_IGNORE);
    }
  }
}

void Socket::register_memory(void* buffer, size_t size) {
  // No-op for MPI+UCX: memory registration is handled internally by UCX
  (void)buffer;
  (void)size;
}

std::vector<iovec> Socket::poll_completed_send() {
  std::vector<iovec> iov_vect;

  auto it = m_pending_send.begin();
  while (it != m_pending_send.end()) {
    int flag = 0;
    MPI_Status status;
    int ret = MPI_Test(&it->second.request, &flag, &status);
    if (ret != MPI_SUCCESS) {
      throw exception::socket::generic_error(
          "Error on MPI_Test for send completion");
    }
    if (flag) {
      iov_vect.push_back({it->first, it->second.size});
      it = m_pending_send.erase(it);
    } else {
      ++it;
    }
  }

  return iov_vect;
}

std::vector<iovec> Socket::poll_completed_recv() {
  std::vector<iovec> iov_vect;

  auto it = m_pending_recv.begin();
  while (it != m_pending_recv.end()) {
    int flag = 0;
    MPI_Status status;
    int ret = MPI_Test(&it->second.request, &flag, &status);
    if (ret != MPI_SUCCESS) {
      throw exception::socket::generic_error(
          "Error on MPI_Test for recv completion");
    }
    if (flag) {
      // Return the original posted buffer size (consistent with RDMA behavior)
      iov_vect.push_back({it->first, it->second.size});
      it = m_pending_recv.erase(it);
    } else {
      ++it;
    }
  }

  return iov_vect;
}

void Socket::post_send(iovec const& iov) {
  if (!available_send()) {
    throw exception::socket::generic_error(
        "Error on post_send: no credits available");
  }

  PendingOp op;
  op.size = iov.iov_len;

  int ret = MPI_Isend(
      iov.iov_base,
      static_cast<int>(iov.iov_len),
      MPI_BYTE,
      m_peer_rank,
      DATA_TAG,
      MPI_COMM_WORLD,
      &op.request);

  if (ret != MPI_SUCCESS) {
    throw exception::socket::generic_error(
        "Error on MPI_Isend");
  }

  auto p = m_pending_send.insert(
      std::pair<void*, PendingOp>(iov.iov_base, op));
  if (!p.second) {
    throw exception::socket::generic_error(
        "Error on insert: key element already exists");
  }
}

void Socket::post_recv(iovec const& iov) {
  if (!available_recv()) {
    throw exception::socket::generic_error(
        "Error on post_recv: no credits available");
  }

  PendingOp op;
  op.size = iov.iov_len;

  int ret = MPI_Irecv(
      iov.iov_base,
      static_cast<int>(iov.iov_len),
      MPI_BYTE,
      m_peer_rank,
      DATA_TAG,
      MPI_COMM_WORLD,
      &op.request);

  if (ret != MPI_SUCCESS) {
    throw exception::socket::generic_error(
        "Error on MPI_Irecv");
  }

  auto p = m_pending_recv.insert(
      std::pair<void*, PendingOp>(iov.iov_base, op));
  if (!p.second) {
    throw exception::socket::generic_error(
        "Error on insert: key element already exists");
  }
}

bool Socket::available_send() {
  return m_pending_send.size() < m_credits;
}

bool Socket::available_recv() {
  return m_pending_recv.size() < m_credits;
}

std::vector<iovec> Socket::pending_send() {
  std::vector<iovec> iov_vect;
  iov_vect.reserve(m_pending_send.size());
  for (auto const& pair : m_pending_send) {
    iov_vect.push_back({pair.first, pair.second.size});
  }
  return iov_vect;
}

std::vector<iovec> Socket::pending_recv() {
  std::vector<iovec> iov_vect;
  iov_vect.reserve(m_pending_recv.size());
  for (auto const& pair : m_pending_recv) {
    iov_vect.push_back({pair.first, pair.second.size});
  }
  return iov_vect;
}

std::string Socket::peer_hostname() {
  return m_peer_hostname;
}

}
