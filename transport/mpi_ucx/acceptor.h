#ifndef TRANSPORT_MPI_UCX_ACCEPTOR_H
#define TRANSPORT_MPI_UCX_ACCEPTOR_H

#include <memory>
#include <string>

#include <mpi.h>

#include "transport/mpi_ucx/socket.h"

namespace lseb {

class Acceptor {

  uint32_t m_credits;

 public:

  Acceptor(int credits);
  Acceptor(Acceptor const& other) = delete;  // non construction-copyable
  Acceptor& operator=(Acceptor const&) = delete;  // non copyable
  ~Acceptor() = default;
  void listen(std::string const& hostname, std::string const& port);
  std::unique_ptr<Socket> accept();
};

}

#endif
