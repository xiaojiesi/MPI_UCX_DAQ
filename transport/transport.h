#ifndef TRANSPORT_TRANSPORT_H
#define TRANSPORT_TRANSPORT_H

#ifdef VERBS
#include "transport/verbs/socket.h"
#include "transport/verbs/acceptor.h"
#include "transport/verbs/connector.h"
#elif defined(FI_VERBS) || defined(FI_TCP)
#include "transport/libfabric/socket.h"
#include "transport/libfabric/acceptor.h"
#include "transport/libfabric/connector.h"
#elif defined(MPI_UCX)
#include "transport/mpi_ucx/socket.h"
#include "transport/mpi_ucx/acceptor.h"
#include "transport/mpi_ucx/connector.h"
#else
static_assert(true, "Missing transport layer!");
#endif

#endif
