/*
A hybrid matrix-vector product, y = A x, with a dense n x n matrix. Rank 0
has A and x: it sends a block of rows of A to each process, and x to all the
processes. Each process computes its part of y with its OpenMP threads, and
rank 0 collects y.

compile with
  mpic++ -Wall -std=c++20 -O3 -fopenmp assignment.cpp -o assignment
and run it with
  OMP_NUM_THREADS=4 mpirun -n 2 --map-by slot:PE=4 ./assignment
*/

#include <mpi.h>
#include <omp.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

int main(int argc, char **argv) {
  int provided;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
  int size;
  int rank;
  MPI_Comm_size(MPI_COMM_WORLD, &size);
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);
  if (provided < MPI_THREAD_FUNNELED)
    MPI_Abort(MPI_COMM_WORLD, 1);

  // Only rank 0 has A, x, and y computed with one process, to check the result.
  // A is stored by rows: the entry (i, j) is A[i * n + j].
  int n = 0;
  std::vector<double> A;
  std::vector<double> x;
  std::vector<double> y_check;
  if (rank == 0) {
    n = 4000;
    A.resize(n * n);
    x.resize(n);
    for (int i = 0; i < n; ++i) {
      x[i] = 1.0 / (i + 1);
      for (int j = 0; j < n; ++j)
        A[i * n + j] = 1.0 / (i + j + 1);
    }
    y_check.resize(n, 0.);
    for (int i = 0; i < n; ++i)
      for (int j = 0; j < n; ++j)
        y_check[i] += A[i * n + j] * x[j];
  }

  const double start = MPI_Wtime();

  // TODO 1: all the processes need n, and all of x (MPI_Bcast). On the
  //         processes other than 0, x is empty: resize it first.

  // TODO 2: the rows of each process, and the first one, as counts and
  //         displacements in Lab 8, mpi/01-normalize. To send the rows of A you
  //         need them in entries: a row is n numbers.
  const int local_rows = 0;

  // TODO 3: each process receives its rows of A in local_A (MPI_Scatterv)
  std::vector<double> local_A(local_rows * n);

  // TODO 4: the local product, with the rows divided among the threads
  std::vector<double> local_y(local_rows);
  const double start_product = MPI_Wtime();
  for (int i = 0; i < local_rows; ++i) {
    // local_y[i] = row i of local_A times x
  }
  const double time_product = MPI_Wtime() - start_product;

  // TODO 5: rank 0 collects the blocks local_y into y (MPI_Gatherv)
  std::vector<double> y;
  if (rank == 0)
    y.resize(n);

  const double time = MPI_Wtime() - start;

  if (rank == 0) {
    // Each y[i] is computed with the same operations, in the same order, as
    // y_check[i]: the two must be equal, not only close
    double difference = 0;
    for (int i = 0; i < n; ++i)
      difference = std::max(difference, std::abs(y[i] - y_check[i]));
    std::cout << size << " x " << omp_get_max_threads() << ", n = " << n << ": "
              << (difference == 0 ? "PASSED" : "FAILED") << ", time = " << time
              << " s, of which the product on rank 0: " << time_product << " s" << std::endl;
  }

  MPI_Finalize();
  return 0;
}
