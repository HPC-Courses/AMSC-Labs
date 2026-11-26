/*
A hybrid matrix-vector product, y = A x, with a dense n x n matrix. Rank 0
has A and x: it sends a block of rows of A to each process, and x to all the
processes. Each process computes its part of y with its OpenMP threads, and
rank 0 collects y. Solution.

compile with
  mpic++ -Wall -std=c++20 -O3 -fopenmp solution.cpp -o solution
and run it with
  OMP_NUM_THREADS=4 mpirun -n 2 --map-by slot:PE=4 ./solution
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

  // 1. All the processes need n, and all of x
  MPI_Bcast(&n, 1, MPI_INT, 0, MPI_COMM_WORLD);
  x.resize(n); // on rank 0 nothing changes, on the others x was empty
  MPI_Bcast(x.data(), n, MPI_DOUBLE, 0, MPI_COMM_WORLD);

  // 2. The rows of each process, as in Lab 8, mpi/01-normalize. A row is n numbers:
  //    to send A we count entries, to collect y we count rows.
  std::vector<int> rows(size);
  std::vector<int> first_row(size, 0);
  std::vector<int> entries(size);
  std::vector<int> first_entry(size);
  for (int r = 0; r < size; ++r) {
    rows[r] = n / size + (r < n % size ? 1 : 0);
    if (r > 0)
      first_row[r] = first_row[r - 1] + rows[r - 1];
    entries[r] = rows[r] * n;
    first_entry[r] = first_row[r] * n;
  }
  const int local_rows = rows[rank];

  // 3. Each process receives its rows of A
  std::vector<double> local_A(local_rows * n);
  MPI_Scatterv(A.data(), entries.data(), first_entry.data(), MPI_DOUBLE, local_A.data(), local_rows * n,
               MPI_DOUBLE, 0, MPI_COMM_WORLD);

  // 4. The local product: each row is computed by one thread, which writes
  //    only its own local_y[i]. There is no data race, as in the
  //    vmult_parallel of Lab 7.
  std::vector<double> local_y(local_rows);
  const double start_product = MPI_Wtime();
#pragma omp parallel for
  for (int i = 0; i < local_rows; ++i) {
    double yi = 0;
    for (int j = 0; j < n; ++j)
      yi += local_A[i * n + j] * x[j];
    local_y[i] = yi;
  }
  const double time_product = MPI_Wtime() - start_product;

  // 5. Rank 0 collects the blocks of y
  std::vector<double> y;
  if (rank == 0)
    y.resize(n);
  MPI_Gatherv(local_y.data(), local_rows, MPI_DOUBLE, y.data(), rows.data(), first_row.data(),
              MPI_DOUBLE, 0, MPI_COMM_WORLD);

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
