#ifndef TRANSPORT_MPI_UCX_CONNECTOR_H
#define TRANSPORT_MPI_UCX_CONNECTOR_H

#include <memory>
#include <string>

#include <mpi.h>

#include "transport/mpi_ucx/socket.h"

namespace lseb {

class Connector {

  uint32_t m_credits;

 public:

  Connector(int credits);
  Connector(Connector const& other) = delete;  // non construction-copyable
  Connector& operator=(Connector const&) = delete;  // non copyable
  std::unique_ptr<Socket> connect(
      std::string const& hostname,
      std::string const& port);
};

}

#endif
