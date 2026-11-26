/*
pi = integral of 4 / (1 + x^2) between 0 and 1, with the midpoint rule on
n intervals. The intervals are divided among the MPI processes, and the
intervals of each process among its OpenMP threads.

compile with
  mpic++ -Wall -std=c++20 -O3 -fopenmp assignment.cpp -o assignment
and run it with 2 processes and 4 threads in each process with
  OMP_NUM_THREADS=4 mpirun -n 2 --map-by slot:PE=4 ./assignment
(each process gets 4 CPUs of its own), or with
  OMP_NUM_THREADS=4 mpirun -n 2 --bind-to none ./assignment
(no binding: check yourself that processes x threads <= CPUs)
*/

#include <mpi.h>
#include <omp.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers> // std::numbers::pi

int main(int argc, char **argv) {
  // Only the thread that runs main makes MPI calls, outside the parallel regions
  int provided;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
  int size;
  int rank;
  MPI_Comm_size(MPI_COMM_WORLD, &size);
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);
  if (provided < MPI_THREAD_FUNNELED)
    MPI_Abort(MPI_COMM_WORLD, 1);

  const long long n = 400'000'000; // the number of intervals
  const double h = 1.0 / n;

  // The intervals of this process, from first to last - 1. The first
  // n % size processes get one interval more (the block partition of Lab 7).
  const long long block = n / size;
  const long long rest = n % size;
  const long long first = rank * block + std::min<long long>(rank, rest);
  const long long last = first + block + (rank < rest ? 1 : 0);

  const double start = MPI_Wtime(); // the time, in seconds

  // TODO 1: divide the loop among the threads of this process, with
  //         #pragma omp parallel for and a reduction on sum.
  double sum = 0;
  for (long long i = first; i < last; ++i) {
    const double x = (i + 0.5) * h; // the midpoint of interval i
    sum += 4.0 / (1.0 + x * x);
  }
  const double local_pi = h * sum; // the integral on the intervals of this process

  // TODO 2: the sum of the local_pi of all the processes, on rank 0, with MPI_Reduce
  double pi = 0;

  const double time = MPI_Wtime() - start;
  if (rank == 0)
    std::cout << size << " x " << omp_get_max_threads() << ": pi = " << std::setprecision(16) << pi
              << ", error = " << std::setprecision(2) << std::abs(pi - std::numbers::pi)
              << ", time = " << std::setprecision(3) << time << " s" << std::endl;

  (void)local_pi; // only to avoid the warning "unused variable": remove it
  MPI_Finalize();
  return 0;
}
