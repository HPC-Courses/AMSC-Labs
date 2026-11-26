/*
Assignment.
One generic function that reduces the data of all the MPI processes:
  - mpi_type<T>  a trait: the MPI datatype of the C++ type T
  - mpi_op<Op>   a trait: the MPI operation of the C++ operation Op
  - mpi_transform_reduce  std::transform_reduce on the data of this process,
                          with the TBB threads, then MPI_Allreduce

We use it on f(x) = sin(x) exp(-x/10), on n points of [0, 100]:
the integral, the number of points where f < 0, and the maximum of |f|.

compile with
  mpic++ -Wall -std=c++20 -O3 assignment.cpp -o assignment -ltbb
and run with
  mpirun -n 2 --map-by slot:PE=4 ./assignment     each process: 4 CPUs, 4 threads
  mpirun -n 2 --bind-to none ./assignment 4       no binding, at most 4 threads
*/

#include <mpi.h>

#include <tbb/global_control.h>
#include <tbb/task_arena.h>

#include <algorithm>
#include <cmath>
#include <execution>
#include <functional>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

// ---------------------------------------------------------------------------
// The MPI datatype of a C++ type
// ---------------------------------------------------------------------------

// Always false, but only when the template is instantiated
template <typename T> inline constexpr bool always_false = false;

// The primary template: used only for the types without a specialization
template <typename T> struct mpi_type {
  static_assert(always_false<T>, "mpi_type: no MPI datatype for this type");
};

template <> struct mpi_type<double> {
  static MPI_Datatype value() { return MPI_DOUBLE; }
};

// TODO 3: the specialization you need for the count (see main)

// ---------------------------------------------------------------------------
// The MPI operation of a C++ operation
// ---------------------------------------------------------------------------

// The maximum of two values, as a function object (as std::plus<>)
struct Max {
  template <typename T> T operator()(T const &a, T const &b) const {
    return std::max(a, b);
  }
};

template <typename Op> struct mpi_op {
  static_assert(always_false<Op>, "mpi_op: no MPI operation for this type");
};

template <> struct mpi_op<std::plus<>> {
  static MPI_Op value() { return MPI_SUM; }
};

// TODO 4: the specialization for Max (MPI_MAX)

// ---------------------------------------------------------------------------
// The generic reduction
// ---------------------------------------------------------------------------

// Applies `transform` to all the elements of `local`, on all the processes of
// `comm`, and combines the results with `reduce`. All the processes get the
// result. `init` must be the neutral element of `reduce`: each process starts
// from it.
template <typename T, typename R, typename Reduce, typename Transform>
R mpi_transform_reduce(std::vector<T> const &local, R init, Reduce reduce,
                       Transform transform, MPI_Comm comm) {
  // TODO 1: the data of this process, with std::transform_reduce and the
  // policy std::execution::par
  // TODO 2: the results of all the processes, with MPI_Allreduce. The MPI
  // datatype is mpi_type<R>::value(), the operation mpi_op<Reduce>::value()
  return init;
}

int main(int argc, char **argv) {
  int provided;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
  int rank, size;
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);
  MPI_Comm_size(MPI_COMM_WORLD, &size);
  if (provided < MPI_THREAD_FUNNELED) {
    if (rank == 0)
      std::cerr << "MPI_THREAD_FUNNELED is not supported" << std::endl;
    MPI_Abort(MPI_COMM_WORLD, 1);
  }

  // TBB uses one thread for each CPU this process is bound to.
  // ./assignment 4 allows at most 4 threads.
  int threads = tbb::this_task_arena::max_concurrency();
  if (argc > 1)
    threads = std::stoi(argv[1]);
  tbb::global_control control(tbb::global_control::max_allowed_parallelism,
                              threads);
  threads = tbb::global_control::active_value(
      tbb::global_control::max_allowed_parallelism);

  // n points of [0, L]: x_i = (i + 0.5) h. Each process has a block of them.
  const long long n = 20'000'000;
  const double L = 100., h = L / n;
  const long long first = n * rank / size;
  const long long last = n * (rank + 1) / size;

  double start = MPI_Wtime();

  std::vector<double> local_x(last - first);
  for (long long i = first; i < last; ++i)
    local_x[i - first] = (i + 0.5) * h;

  // f on the points of this process, with the threads of TBB
  std::vector<double> local_f(local_x.size());
  std::transform(std::execution::par, local_x.begin(), local_x.end(),
                 local_f.begin(),
                 [](double x) { return std::sin(x) * std::exp(-x / 10.); });

  // The integral of f, with the midpoint rule
  double integral =
      h * mpi_transform_reduce(local_f, 0., std::plus<>{},
                               [](double f) { return f; }, MPI_COMM_WORLD);

  // The number of points where f < 0
  // TODO 3: transform each f into 1 if f < 0, into 0 otherwise, and sum
  long long negative = 0;

  // The maximum of |f|
  // TODO 4: transform each f into |f|, and combine with Max{}
  double max_abs = 0.;

  double time = MPI_Wtime() - start;

  if (rank == 0) {
    // The exact integral of exp(-a x) sin(x) on [0, L]
    const double a = 0.1;
    const double exact =
        (1. - std::exp(-a * L) * (a * std::sin(L) + std::cos(L))) / (1. + a * a);
    std::cout.precision(15);
    std::cout << "processes: " << size << ", threads for each process: "
              << threads << ", CPUs of the machine: "
              << std::thread::hardware_concurrency() << "\n"
              << "integral = " << integral << ", error = " << std::abs(integral - exact)
              << "\n";
    std::cout.precision(6);
    std::cout << "f < 0 at " << negative << " points of " << n << "\n"
              << "max |f|  = " << max_abs << "\n"
              << "time     = " << time << " s" << std::endl;
  }

  MPI_Finalize();
  return 0;
}
