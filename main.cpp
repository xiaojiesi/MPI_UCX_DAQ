#include <thread>
#include <iostream>
#include <fstream>

#include <boost/asio.hpp>
#include <boost/program_options.hpp>

#include <cassert>
#include <signal.h>

#include "bu/builder_unit.h"
#include "ru/readout_unit.h"

#include "log/log.hpp"
#include "common/configuration.h"
#include "common/dataformat.h"
#include "common/local_ip.h"

#ifdef HAVE_HYDRA
#include "launcher/hydra_launcher.hpp"
#endif //HAVE_HYDRA

#ifdef MPI_UCX
#include <mpi.h>
#include <cstring>
#endif //MPI_UCX

#include "transport/endpoints.h"

using namespace lseb;

int main(int argc, char* argv[]) {

#ifdef MPI_UCX
  // Initialize MPI with thread support (MPI_THREAD_MULTIPLE required
  // because BU and RU threads make concurrent MPI calls)
  int mpi_provided;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_MULTIPLE, &mpi_provided);
  if (mpi_provided < MPI_THREAD_MULTIPLE) {
    std::cerr
      << "MPI does not support MPI_THREAD_MULTIPLE (provided level: "
      << mpi_provided
      << "). This is required for LSEB MPI_UCX transport."
      << std::endl;
    MPI_Finalize();
    return EXIT_FAILURE;
  }
#endif //MPI_UCX

  std::string str_conf;
  std::string str_logdir;
  std::string str_nodename;
  int timeout = 0;

  boost::program_options::options_description desc("Options");

  desc.add_options()("help,h", "Print help messages.")(
      "configuration,c",
      boost::program_options::value<std::string>(&str_conf)->required(),
      "Configuration JSON file.")(
      "logdir,l",
      boost::program_options::value<std::string>(&str_logdir),
      "Log directory (default is standard output)")(
      "nodename,n",
      boost::program_options::value<std::string>(&str_nodename),
      "Node name (default is the hostname)")(
      "timeout,t",
      boost::program_options::value<int>(&timeout),
      "Timeout in seconds (default is infinite)");

  try {
    boost::program_options::variables_map vm;
    boost::program_options::store(
        boost::program_options::command_line_parser(argc, argv).options(desc)
            .run(),
        vm);
    if (vm.count("help")) {
      std::cout << desc << std::endl;
      return EXIT_SUCCESS;
    }
    boost::program_options::notify(vm);
  } catch (const boost::program_options::error& e) {
    std::cerr << e.what() << std::endl << desc << std::endl;
    return EXIT_FAILURE;
  }

  if (timeout < 0) {
    std::cerr << "Wrong timeout: can't be negative!\n";
    return EXIT_FAILURE;
  }

  // Open configuration file

  std::ifstream f(str_conf);
  if (!f) {
    std::cerr << str_conf << ": No such file or directory\n";
    return EXIT_FAILURE;
  }
  Configuration configuration = read_configuration(f);

  // Check node name

  if (str_nodename.empty()) {
    str_nodename = boost::asio::ip::host_name();
  }

  // Configure log

  std::string log_level = configuration.get<std::string>("LOG_LEVEL");

  async_log::init();

  std::string logdir_postfix = "/" + str_nodename;
  str_logdir.append(logdir_postfix);

  if (str_logdir == logdir_postfix) {
    async_log::add_console(severity_from_string(log_level));
  } else {
    async_log::add_file(
        str_logdir,
        1024 * 1024, // rotate log file every 1 GB
        severity_from_string(log_level));
  }

  LOG_DEBUG << configuration << std::endl;

  LOG_INFO << "Node name: " << str_nodename;

  int id = -1;

  /****** Setup Launcher / exchange addresses ******/
#ifdef MPI_UCX
  // MPI_UCX mode: use MPI for process management and address exchange
  {
    int mpi_rank, mpi_world_size;
    MPI_Comm_rank(MPI_COMM_WORLD, &mpi_rank);
    MPI_Comm_size(MPI_COMM_WORLD, &mpi_world_size);
    id = mpi_rank;

    LOG_INFO
      << "MPI_UCX: rank " << mpi_rank
      << " of " << mpi_world_size
      << " (node: " << str_nodename << ")";
  }

#elif defined(HAVE_HYDRA)
  //extract from config
  std::string iface = configuration.get_child("NETWORK").get<std::string>("IFACE");
  int port = configuration.get_child("NETWORK").get<int>("PORT");
  int range = configuration.get_child("NETWORK").get<int>("RANGE");
  if (iface.empty())
  iface = "ib0";
  LOG_DEBUG << "Using iface = " << iface << ", port = " << port << ", range = " << range;

  //get ip
  std::string ip = get_local_ip(iface);

  //exchange
  HydraLauncher launcher;
  launcher.initialize(argc,argv);
  char portStr[8];
  sprintf(portStr,"%d",port+launcher.getRank()%range);
  launcher.set("ip",ip);
  launcher.set("port",portStr);
  launcher.commit();
  launcher.barrier();

  //extract id
  id = launcher.getRank();

#else

  Configuration const& ep_child = configuration.get_child("ENDPOINTS");
  for (Configuration::const_iterator it = std::begin(ep_child), e = std::end(
      ep_child); it != e; ++it) {
    if (it->first == str_nodename) {
      id = std::distance(std::begin(ep_child), it);
    }
  }
  if (id == -1) {
    LOG_ERROR
      << "Wrong node name: can't find key \""
      << str_nodename
      << "\" in the ENDPOINTS section of the configuration file!";
    return EXIT_FAILURE;
  }

#endif //MPI_UCX / HAVE_HYDRA

#ifdef MPI_UCX
  // Build endpoint list from MPI: exchange hostnames via MPI_Allgather
  // Each endpoint's "port" field stores the MPI rank (used by Connector)
  std::vector<Endpoint> endpoints;
  {
    int mpi_world_size;
    MPI_Comm_size(MPI_COMM_WORLD, &mpi_world_size);

    char local_hostname[MPI_MAX_PROCESSOR_NAME];
    int name_len;
    MPI_Get_processor_name(local_hostname, &name_len);

    std::vector<char> all_hostnames(mpi_world_size * MPI_MAX_PROCESSOR_NAME, 0);
    MPI_Allgather(
        local_hostname, MPI_MAX_PROCESSOR_NAME, MPI_CHAR,
        all_hostnames.data(), MPI_MAX_PROCESSOR_NAME, MPI_CHAR,
        MPI_COMM_WORLD);

    for (int i = 0; i < mpi_world_size; ++i) {
      std::string hostname(&all_hostnames[i * MPI_MAX_PROCESSOR_NAME]);
      // Port field stores the MPI rank as a string
      endpoints.emplace_back(hostname, std::to_string(i));
    }

    LOG_INFO
      << "MPI_UCX: built endpoint list with "
      << mpi_world_size << " nodes";
    for (int i = 0; i < mpi_world_size; ++i) {
      LOG_DEBUG
        << "  Endpoint " << i << ": " << endpoints[i];
    }
  }
#elif defined(HAVE_HYDRA)
  std::vector<Endpoint> const endpoints = get_endpoints(launcher);
#else //HAVE_HYDRA
  std::vector<Endpoint> const endpoints = get_endpoints(
      configuration.get_child("ENDPOINTS"));
#endif //MPI_UCX / HAVE_HYDRA

  int const max_fragment_size = configuration.get<int>(
      "GENERAL.MAX_FRAGMENT_SIZE");
  if (max_fragment_size <= 0 || max_fragment_size % sizeof(EventHeader)) {
    LOG_ERROR << "Wrong MAX_FRAGMENT_SIZE: " << max_fragment_size;
    return EXIT_FAILURE;
  }

  int const bulk_size = configuration.get<int>("GENERAL.BULKED_EVENTS");
  if (bulk_size <= 0) {
    LOG_ERROR << "Wrong BULKED_EVENTS: " << bulk_size;
    return EXIT_FAILURE;
  }

  int const credits = configuration.get<int>("GENERAL.CREDITS");
  if (credits < 1) {
    LOG_ERROR << "Wrong CREDITS: " << credits;
    return EXIT_FAILURE;
  }

  /************** Memory allocation ******************/

  int const meta_size = sizeof(EventMetaData) * bulk_size * (credits * 2 + 1);
  int const data_size = max_fragment_size * bulk_size * (credits * 2 + 1);

  std::unique_ptr<unsigned char[]> const metadata_ptr(
      new unsigned char[meta_size]);
  std::unique_ptr<unsigned char[]> const data_ptr(new unsigned char[data_size]);

  MetaDataRange metadata_range(
      pointer_cast<EventMetaData>(metadata_ptr.get()),
      pointer_cast<EventMetaData>(metadata_ptr.get() + meta_size));
  DataRange data_range(data_ptr.get(), data_ptr.get() + data_size);

  /********* Generator, Controller and Accumulator **********/

  int const generator_frequency = configuration.get<int>("GENERATOR.FREQUENCY");
  assert(generator_frequency > 0);

  int const mean = configuration.get<int>("GENERATOR.MEAN");
  assert(mean > 0);

  int const stddev = configuration.get<int>("GENERATOR.STD_DEV");
  assert(stddev >= 0);

  LengthGenerator payload_size_generator(
      mean,
      stddev,
      max_fragment_size - sizeof(EventHeader));
  Generator generator(payload_size_generator, metadata_range, data_range, id);
  Controller controller(generator, metadata_range, generator_frequency);
  Accumulator accumulator(controller, metadata_range, data_range, bulk_size);

  /**************** Builder Unit and Readout Unit *****************/

  BuilderUnit bu(endpoints.size(), bulk_size, credits, max_fragment_size, id);

  ReadoutUnit ru(accumulator, credits, id);

  std::thread bu_conn_th(&BuilderUnit::connect, &bu, endpoints);
  std::thread ru_conn_th(&ReadoutUnit::connect, &ru, endpoints);

  bu_conn_th.join();
  ru_conn_th.join();

#ifdef MPI_UCX
  // Global barrier to ensure all nodes have completed connection setup
  // before starting the data transfer phase
  MPI_Barrier(MPI_COMM_WORLD);
  LOG_INFO << "MPI_UCX: all nodes synchronized, starting data transfer";
#endif //MPI_UCX

  std::thread bu_th(&BuilderUnit::run, &bu);
  std::thread ru_th(&ReadoutUnit::run, &ru);

  if (timeout) {
    std::this_thread::sleep_for(std::chrono::seconds(timeout));
  } else {
    bu_th.join();
    ru_th.join();
  }

#ifdef MPI_UCX
  MPI_Finalize();
#endif //MPI_UCX

  return EXIT_SUCCESS;
}
