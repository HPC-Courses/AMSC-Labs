/*
A hybrid program: several MPI processes, and several OpenMP threads in each
process. Each thread prints where it runs. Solution.

compile with
  mpic++ -Wall -std=c++20 -fopenmp solution.cpp -o solution
and run it with 2 processes, and 4 threads in each process, with
  OMP_NUM_THREADS=4 mpirun -n 2 ./solution
To give 4 CPUs to each process:
  OMP_NUM_THREADS=4 mpirun -n 2 --map-by slot:PE=4 ./solution
Without binding:
  OMP_NUM_THREADS=4 mpirun -n 2 --bind-to none ./solution
*/

#include <mpi.h>
#include <omp.h>
#include <sched.h> // sched_getcpu

#include <iostream>
#include <string>

int main(int argc, char **argv) {
  // 1. We tell MPI that the program has threads. FUNNELED: only this thread,
  //    the one that runs main outside the parallel regions, makes MPI calls.
  int provided;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);

  int size;
  int rank;
  MPI_Comm_size(MPI_COMM_WORLD, &size);
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);

  // The levels are ordered: SINGLE < FUNNELED < SERIALIZED < MULTIPLE
  if (provided < MPI_THREAD_FUNNELED) {
    if (rank == 0)
      std::cout << "This MPI library does not support MPI_THREAD_FUNNELED" << std::endl;
    MPI_Abort(MPI_COMM_WORLD, 1);
  }

  char name[MPI_MAX_PROCESSOR_NAME];
  int name_length;
  MPI_Get_processor_name(name, &name_length);

  // 2. Each process opens its own team of threads. rank, size and name are
  //    declared before the region: they are shared by the threads of the
  //    process, which only read them.
#pragma omp parallel
  {
    const int thread = omp_get_thread_num();
    const int threads = omp_get_num_threads();
    const int cpu = sched_getcpu(); // the CPU this thread is running on, now
    std::cout << "rank " + std::to_string(rank) + " of " + std::to_string(size) + ", thread " +
                     std::to_string(thread) + " of " + std::to_string(threads) + ", on " + name +
                     ", CPU " + std::to_string(cpu) + "\n";
  }

  MPI_Finalize();
  return 0;
}
