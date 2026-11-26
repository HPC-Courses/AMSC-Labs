# Laboratory 09 — Hybrid programs: MPI and threads

### 27/11/2026

In Lab 8 the MPI processes exchanged data with collective communications. Each MPI process has its own memory, also when two processes run on the same node. Today each process also starts **threads**, which share its memory: a **hybrid** program, the way a cluster is used. The threads come from OpenMP (section 1), or from the parallel algorithms of Lab 7 (section 2).

This is the last lab of the course. Its last exercise puts together the templates of Labs 4 and 6, the algorithms of Labs 5 and 7, and MPI.

Each exercise has an `assignment`, to be completed, and a `solution`. The ✅ **Checkpoint** at the end of each section shows the output you should get. Whatever you do not finish in class is listed in the [Homework](#homework).

## Outline

- [0. Setup](#0-setup)
- [1. Hybrid programs: MPI + OpenMP](#1-hybrid-programs-mpi--openmp)
- [2. The last exercise: templates, algorithms and MPI](#2-the-last-exercise-templates-algorithms-and-mpi)
- [Homework](#homework)

---

## 0. Setup

Update the repository and move to the directory of this lab, inside the container:
```bash
cd ~/shared-folder/AMSC-Labs
git pull
cd Labs/2026-27/09-hybrid-generic_mpi
nproc
```
The numbers in this text come from a container with 8 CPUs. If `nproc` prints another number, use it where the text says 8. If it prints 1 or 2, give more CPUs to Docker (Docker Desktop: *Settings → Resources*). The VPN is needed only for the homework on the cluster.

---

## 1. Hybrid programs: MPI + OpenMP

A node of the cluster has many cores, which share its memory; two nodes do not share memory. MPI works everywhere, so we can start one MPI process for each core, as in Lab 7. But the cores of one node can also share data: we can start **fewer MPI processes**, for example one for each node, and in each process several **threads**, one for each core (*Introduction to parallel computing*, slide *Shared or distributed memory*: a *hybrid memory system*):
```text
            node 0                                      node 1
+-------------------------------------+    +-------------------------------------+
| rank 0                              |    | rank 1                              |
|  thread 0  thread 1  thread 2  ...  |    |  thread 0  thread 1  thread 2  ...  |
|        one memory, shared           |    |        one memory, shared           |
+-------------------------------------+    +-------------------------------------+
                <----------------- MPI messages ----------------->
```
Fewer processes means fewer messages, and less data copied: if every process needs the vector `x`, with threads there is one copy for each node, not one for each core.

**What we need from OpenMP.** You know OpenMP from another course (and from the lecture *OpenMP*). Here we use only this:

| Code | What it does |
|---|---|
| `#pragma omp parallel` | each thread runs the block `{ ... }` that follows |
| `#pragma omp parallel for reduction(+ : sum)` | the iterations of the `for` are divided among the threads; each thread has its own `sum`, and OpenMP adds them at the end |
| `omp_get_thread_num()`, `omp_get_num_threads()` | who am I, and how many threads are there: the `rank` and `size` of OpenMP |
| `OMP_NUM_THREADS=4 ./main` | runs `main` with 4 threads. Without it, one thread for each CPU the process can use |

**Tell MPI that there are threads.** `MPI_Init` does not know about threads. `MPI_Init_thread` asks for a level of thread support, and writes into `provided` the level that the library gives:

| Level | Who can call MPI |
|---|---|
| `MPI_THREAD_SINGLE` | there is only one thread |
| `MPI_THREAD_FUNNELED` | there are several threads, but only the main thread calls MPI |
| `MPI_THREAD_SERIALIZED` | any thread, one at a time |
| `MPI_THREAD_MULTIPLE` | any thread, at any time |

We use `MPI_THREAD_FUNNELED`, the simplest one: the MPI calls are outside the `#pragma omp parallel` regions, where only the main thread runs.

| Code | What it does |
|---|---|
| `int provided;`<br>`MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);` | as `MPI_Init`, for a program with threads |
| `mpic++ -Wall -std=c++20 -fopenmp main.cpp -o main` | compiles with MPI and OpenMP |

### 1.1 How to launch a hybrid program

`mpirun` **binds** each process to some CPUs: the process, and **all its threads**, can run only there. Unless you ask otherwise, Open MPI 4.1, the version of the container, binds each process to **one core** when there are 1 or 2 processes, and to a whole socket with more processes: in the container, one socket has all the 8 CPUs. Open MPI 5, the version of the cluster, binds each process to one core in both cases. With 4 threads bound to one core, the 4 threads take turns on that core: the result is right, and the program is slow.

So, when the processes have threads, you must tell `mpirun` where the threads can run. There are two ways, here with 2 processes and 4 threads in each process:

| Command | Binding | The threads |
|---|---|---|
| `OMP_NUM_THREADS=4 mpirun -n 2 ./main` | chosen by Open MPI: here one core for each process | **4 threads on 1 core** |
| `OMP_NUM_THREADS=4 mpirun -n 2 --bind-to none ./main` | none: the operating system moves the threads on all the CPUs | any CPU of the machine; nothing is reserved |
| `OMP_NUM_THREADS=4 mpirun -n 2 --map-by slot:PE=4 ./main` | 4 CPUs for each process (PE: *processing element*), its own | 4 threads on 4 CPUs |
| `mpirun --report-bindings ...` | prints the CPUs each process can use | |

> ⚠️ **`--bind-to none` does not reserve CPUs.** The `README.md` of [`MPI/MatrixVectorProduct`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel/MPI/MatrixVectorProduct), in the examples of the course, says:
> *"For the hybrid build, use Open MPI's `--bind-to none` unless you explicitly allocate multiple cores to each rank. Depending on its version and launch configuration, Open MPI may bind a rank to a single core. Its OpenMP threads inherit that CPU affinity and can then compete for the same core, preventing useful scaling when `-t` increases. `--bind-to none` disables MPI process binding, allowing the operating system to schedule the threads across the available CPUs; it does not itself pin individual threads or reserve cores."*
>
> With `--bind-to none`, **you** must check that processes × threads ≤ CPUs: `mpirun` does not check it. If you ask for more threads than CPUs, the threads share the CPUs, and nothing tells you. `--map-by slot:PE=4` instead reserves 4 CPUs for each process, and refuses to start if they are not there (`--map-by slot:PE=4 --bind-to core` in the `README.md` is the same: with `PE`, Open MPI binds to cores).

The rules of a hybrid launch:
1. **Always say how many threads**: `OMP_NUM_THREADS` for OpenMP (for the threads of the parallel algorithms, see section 2).
2. **Processes × threads ≤ CPUs.**
3. **Give the threads their CPUs**: `--map-by slot:PE=<threads>`, or `--bind-to none`.
4. **Check** with `--report-bindings`: the defaults change from version to version.

### 1.2 Who runs where?

[`hybrid/01-where/assignment.cpp`](hybrid/01-where/assignment.cpp) prints a line for each thread of each process, with the CPU where the thread runs (`sched_getcpu()`):
```bash
cd hybrid/01-where
mpic++ -Wall -std=c++20 -fopenmp assignment.cpp -o assignment
OMP_NUM_THREADS=4 mpirun -n 2 ./assignment
```

**Your tasks**:
1. TODO 1: `MPI_Init_thread` with `MPI_THREAD_FUNNELED`, and uncomment the check of `provided`. TODO 2: the parallel region. How many lines do you expect?
2. Run with `OMP_NUM_THREADS=4 mpirun -n 2 --report-bindings`: on which CPUs do the 4 threads of rank 0 run? What does Open MPI print?
3. The same with `--bind-to none`, then with `--map-by slot:PE=4`, both with `--report-bindings`. What is the difference between the two?
4. Run without `OMP_NUM_THREADS`: `mpirun -n 2 ./assignment`, then `mpirun -n 4 ./assignment | wc -l` and `mpirun -n 2 --bind-to none ./assignment | wc -l`. How many threads does each process have?
5. **Now break it**: `OMP_NUM_THREADS=4 mpirun -n 4 --map-by slot:PE=4 ./assignment`. How many CPUs are you asking for? Then replace `--map-by slot:PE=4` with `--bind-to none`: what happens now?

✅ **Checkpoint.** After task 3, with `--map-by slot:PE=4` (in another order, with the name of your container; a thread can also move to another CPU of its process):
```
rank 0 of 2, thread 0 of 4, on b6da800edbc2, CPU 0
rank 0 of 2, thread 1 of 4, on b6da800edbc2, CPU 1
rank 0 of 2, thread 2 of 4, on b6da800edbc2, CPU 3
rank 0 of 2, thread 3 of 4, on b6da800edbc2, CPU 2
rank 1 of 2, thread 0 of 4, on b6da800edbc2, CPU 4
rank 1 of 2, thread 1 of 4, on b6da800edbc2, CPU 5
rank 1 of 2, thread 2 of 4, on b6da800edbc2, CPU 6
rank 1 of 2, thread 3 of 4, on b6da800edbc2, CPU 7
```
Solution: [`solution.cpp`](hybrid/01-where/solution.cpp).

<details>
<summary>Answers</summary>

- 1: `int provided; MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);` in place of `MPI_Init`, and `#pragma omp parallel` before the block. 2 processes × 4 threads: 8 lines.
- 2: all the threads of rank 0 print `CPU 0`, and all those of rank 1 `CPU 1`. `--report-bindings` prints
  ```
  MCW rank 0 bound to socket 0[core 0[hwt 0]]: [B/././././././.]
  MCW rank 1 bound to socket 0[core 1[hwt 0]]: [./B/./././././.]
  ```
  Each process is bound to one core, and its 4 threads share it: the program uses 2 of the 8 CPUs.
- 3: with `--bind-to none`, `MCW rank 0 is not bound (or bound to all available processors)`: the 8 threads run on any CPU, and the operating system can move them, also onto the same CPU. With `--map-by slot:PE=4`, rank 0 can use the CPUs 0–3 (`[B/B/B/B/./././.]`) and rank 1 the CPUs 4–7: each process has 4 CPUs of its own. Both give each thread a CPU here; only `--map-by` makes sure of it.
- 4: with `-n 2`, one thread for each process: OpenMP starts one thread for each CPU the process can use, and the process is bound to one core. With `-n 4` each process is bound to the socket, sees all 8 CPUs, and starts 8 threads: 32 lines, 32 threads on 8 CPUs. With `--bind-to none` each process sees 8 CPUs too: 16 lines. On the cluster, with Open MPI 5, `-n 4` would give one thread for each process, as `-n 2`; with `--bind-to none`, each process would start one thread for each CPU of the **node**, for example 112. **Always set `OMP_NUM_THREADS` in a hybrid program.**
- 5: 4 processes × 4 CPUs = 16 CPUs, and the container has 8. `mpirun` refuses to start: `A request was made to bind to that would result in binding more processes than cpus on a resource`. With `--bind-to none` it starts without any message: 16 lines, 16 threads on 8 CPUs, two threads for each CPU. This is the warning of the `README.md`: `--bind-to none` does not check rule 2.

</details>

### 1.3 How fast? π with the midpoint rule

$\pi = \int_0^1 \frac{4}{1 + x^2}\, dx$. The midpoint rule on $n$ intervals of width $h = 1/n$ gives $\pi \approx h \sum_{i=0}^{n-1} f(x_i)$, with $x_i = (i + 0.5) h$. As the Simpson rule of the lecture (*Introduction to MPI*, slides *An example: parallel composite Simpson quadrature* to *The code*), the intervals are divided among the processes in blocks. Here each process also divides its block among its threads:
```text
intervals 0 ... n-1
|------------ rank 0 -----------|----------- rank 1 -----------|      MPI: a block for each process
| thr 0 | thr 1 | thr 2 | thr 3 | thr 0 | thr 1 | ...                 OpenMP: the block among the threads
     sum of rank 0 (reduction)       sum of rank 1
            +------------- MPI_Reduce -------------> rank 0: pi
```
[`hybrid/02-pi/assignment.cpp`](hybrid/02-pi/assignment.cpp) already calls `MPI_Init_thread`, and computes `first` and `last` as in Lab 7. With $n = 4 \cdot 10^8$ it takes about 0.65 s on one core:
```bash
cd ../02-pi
mpic++ -Wall -std=c++20 -O3 -fopenmp assignment.cpp -o assignment
OMP_NUM_THREADS=4 mpirun -n 2 --map-by slot:PE=4 ./assignment
```

**Your tasks**:
1. TODO 1: the loop among the threads, with a reduction on `sum`. TODO 2: the total on rank 0 with `MPI_Reduce`. The error should be about $10^{-13}$.
2. Run with 1 process and 1 thread, then with 8 CPUs split in 4 ways, first with `--map-by`, then with `--bind-to none`:
   ```bash
   OMP_NUM_THREADS=1 mpirun -n 1 ./assignment
   for t in 1 2 4 8; do OMP_NUM_THREADS=$t mpirun -n $((8 / t)) --map-by slot:PE=$t ./assignment; done
   for t in 1 2 4 8; do OMP_NUM_THREADS=$t mpirun -n $((8 / t)) --bind-to none ./assignment; done
   ```
   Which combination is the fastest? How many times faster than 1 × 1?
3. **Now break it**: without `--map-by` and `--bind-to`. Run `OMP_NUM_THREADS=4 mpirun -n 2 ./assignment`, `OMP_NUM_THREADS=8 mpirun -n 1 ./assignment`, and `OMP_NUM_THREADS=8 ./assignment` without `mpirun`. Explain the times with what you saw in 1.2.

✅ **Checkpoint.** After task 2, with `--map-by` (the times change from run to run, the digits do not):
```
1 x 1: pi = 3.141592653589552, error = 2.4e-13, time = 0.681 s
8 x 1: pi = 3.141592653589885, error = 9.1e-14, time = 0.161 s
4 x 2: pi = 3.141592653589884, error = 9.1e-14, time = 0.16 s
2 x 4: pi = 3.141592653589885, error = 9.1e-14, time = 0.169 s
1 x 8: pi = 3.141592653589885, error = 9.1e-14, time = 0.16 s
```
With `--bind-to none`, the same digits, and about the same times. Solution: [`solution.cpp`](hybrid/02-pi/solution.cpp).

<details>
<summary>Answers</summary>

- 1:
  ```cpp
  #pragma omp parallel for reduction(+ : sum)
  for (long long i = first; i < last; ++i) { ... }
  ```
  and `MPI_Reduce(&local_pi, &pi, 1, MPI_DOUBLE, MPI_SUM, 0, MPI_COMM_WORLD);`, outside the parallel region: with `MPI_THREAD_FUNNELED` only the main thread calls MPI.
- 2: the four combinations take the same time, about 0.16 s, about 4 times faster than 1 × 1, with `--map-by` and with `--bind-to none`. Not 8 times: the container runs on a laptop, and its cores are not all equally fast. Fewer processes and more threads are not faster here: each process sends one number, so there is almost no communication to save, and the 8 CPUs do the same work in any split. Hybrid pays when the processes exchange much data: see the [Hard] exercise.
- 3: `2 x 4` takes 0.35 s, and `1 x 8` with `mpirun` 0.66 s, as `1 x 1`. Each process is bound to one core (1.2, task 2), so the 2 processes use 2 cores and the single process uses 1 core. Without `mpirun` the program is not bound, and `1 x 8` takes 0.16 s. The result is right in every case: **a wrong binding does not give an error, only a slow program**.

</details>

---

## 2. The last exercise: templates, algorithms and MPI

In Lab 8 each MPI call had its datatype written by hand: `MPI_DOUBLE`, `MPI_INT`. Here we write **one** function template, `mpi_transform_reduce`, and we call it three times, with results of different types: a `double` for an integral, a `long long` for a count. Inside the function the type of the result is a template parameter, `R`, so we cannot write `MPI_DOUBLE` by hand: we do not know what `R` is. We need something that, given a type, gives its MPI datatype at compile time: a **trait**, a class template with one specialization for each type. `std::numeric_limits<T>` is a trait of the Standard Library: `std::numeric_limits<double>::max()` is the largest `double`.

The lecture solves the same problem with `mpi_typeof()` (*Introduction to MPI*, slide *mpi_utils.hpp*), and it would work here too. We write a trait because it is the template exercise of today, and because a type without its specialization does not compile, while an overload may accept a conversion (`mpi_typeof(1.f)` returns `MPI_DOUBLE`).

The function reduces the data in two steps: inside each process with the threads of the parallel algorithms, then among the processes with MPI. It is a hybrid program, without OpenMP.
```text
                  rank 0                               rank 1
  local = | f0 f1 f2 ... |              local = | ... f(n-1) |
     std::transform_reduce(std::execution::par)     (TBB threads, Lab 7)
                 local result                        local result
                       +-------- MPI_Allreduce --------+         (Lab 8)
                              result, on every process
```

We compute three numbers on $f(x) = \sin(x)\, e^{-x/10}$, the function of Lab 7, at $n = 2 \cdot 10^7$ points $x_i = (i + 0.5) h$ of $[0, 100]$, with $h = 100/n$: the integral of $f$ with the midpoint rule, the number of points where $f < 0$, and the maximum of $|f|$. Each process has a block of points, as in 1.3.

| Code | What it does |
|---|---|
| `template <typename T> struct mpi_type { static_assert(always_false<T>, "..."); };` | the primary template: it is used for the types without a specialization, and it stops the compilation with the message |
| `template <> struct mpi_type<double> { static MPI_Datatype value() { return MPI_DOUBLE; } };` | a full specialization, for `double` only (*Class templates*, slide 12) |
| `mpi_type<R>::value()` | the MPI datatype of `R`, chosen at compile time |
| `template <typename T> inline constexpr bool always_false = false;` | always `false`, but it depends on `T`, so the compiler checks the `static_assert` only when the primary template is instantiated. With older compilers, `static_assert(false)` fails even if nobody uses the primary template (g++ 13 accepts it, as C++23 does): `always_false<T>` works everywhere |
| `std::transform_reduce(std::execution::par, b, e, init, reduce, transform)` | applies `transform` to each element, and combines the results with `reduce`, starting from `init` (Lab 7). The result has the type of `init` (Lab 5) |
| `MPI_Allreduce(&local, &result, 1, datatype, op, comm)` | combines `local` of all the processes with `op`, and gives `result` to all of them (Lab 8) |
| `MPI_SUM`, `MPI_MAX` | the MPI operations for `std::plus<>` and for the maximum |
| `mpic++ -Wall -std=c++20 -O3 main.cpp -o main -ltbb` | compiles with MPI and the parallel algorithms (Lab 7: `-ltbb`) |

In [`generic/01-transform_reduce/assignment.cpp`](generic/01-transform_reduce/assignment.cpp) the trait `mpi_type` has only the specialization for `double`, and the trait `mpi_op`, the same idea for the operations, has only `std::plus<>`. The values of $f$ on each process are already in `local_f`.
```bash
cd ../../generic/01-transform_reduce
mpic++ -Wall -std=c++20 -O3 assignment.cpp -o assignment -ltbb
mpirun -n 2 --map-by slot:PE=4 ./assignment
```
It prints `integral = 0`: `mpi_transform_reduce` only returns `init`.

### Step 1 — The function template

```cpp
template <typename T, typename R, typename Reduce, typename Transform>
R mpi_transform_reduce(std::vector<T> const &local, R init, Reduce reduce,
                       Transform transform, MPI_Comm comm);
```

**Your tasks**:
1. TODO 1: `std::transform_reduce` with `std::execution::par` on `local`. TODO 2: `MPI_Allreduce` of its result, with `mpi_type<R>::value()` and `mpi_op<Reduce>::value()`. Compile and run: the error of the integral should be about $10^{-12}$.
2. Each process calls `std::transform_reduce` with `init`. What would the integral be with `init = 1.` and 2 processes? Why do we ask `init` to be the **neutral element** of `reduce` (0 for the sum)?

### Step 2 — A result of another type

**Your tasks**:
1. TODO 3 in `main`: the number of points where $f < 0$, with `mpi_transform_reduce`. The transform returns 1 if $f < 0$, 0 otherwise, and the sum counts them. Which `init` do you pass, and so which is `R`? Compile, and read the error.
2. Write the specialization of `mpi_type` that the error asks for. For `long long` the MPI datatype is `MPI_LONG_LONG` (it is not in the table of the slide *MPI data types*, but it is in MPI).
3. **Now break it**: (a) pass `0L` instead of `0LL`. On Linux, `long` and `long long` both have 64 bits: why does it not compile? (b) In the integral, pass `0` instead of `0.`; if it does not compile, add the specialization for `int` (`MPI_INT`). What is the integral? Does the compiler say anything?

### Step 3 — Another operation

**Your tasks**:
1. TODO 4: the maximum of $|f|$, with the function object `Max`, already written. Compile, read the error, and write the specialization of `mpi_op` for `Max`.
2. `init = 0.` is right for the maximum of $|f|$. Would it be right for the maximum of $f$, for any function $f$?

### Step 4 — How many threads?

The threads of `std::execution::par` are not OpenMP threads: TBB starts one for each CPU the process is bound to, and does not read `OMP_NUM_THREADS`. The program prints how many threads TBB uses, and accepts one argument: `./solution 4` allows at most 4 threads for each process, with `tbb::global_control` (Lab 7): it plays the role of `OMP_NUM_THREADS`, as the option `-t` of the program of the `README.md`.

**Your tasks**: run these launches, and write down the threads for each process and the time.
```bash
mpirun -n 1 ./assignment 1
mpirun -n 2 ./assignment
OMP_NUM_THREADS=4 mpirun -n 2 ./assignment
mpirun -n 2 --map-by slot:PE=4 ./assignment
mpirun -n 2 --bind-to none ./assignment
mpirun -n 2 --bind-to none ./assignment 4
mpirun -n 8 ./assignment
mpirun -n 8 --bind-to none ./assignment 1
```
Explain each line with the rules of 1.1. Which launches break rule 2?

✅ **Checkpoint.** With `mpirun -n 2 --map-by slot:PE=4 ./solution` (the last digits of the integral, and the time, change at each run):
```
processes: 2, threads for each process: 4, CPUs of the machine: 8
integral = 0.990062524436888, error = 1.02706732008073e-12
f < 0 at 9946903 points of 20000000
max |f|  = 0.858913
time     = 0.169788 s
```
And Step 4 (three runs):

| Launch | Threads for each process | Time (s) |
|---|---|---|
| `-n 1 ./solution 1` | 1 | 0.58–0.68 |
| `-n 2` | 1 | 0.31–0.44 |
| `-n 2 --map-by slot:PE=4` | 4 | 0.16–0.18 |
| `-n 2 --bind-to none` | 8 | 0.17–0.18 |
| `-n 2 --bind-to none ./solution 4` | 4 | 0.17–0.19 |
| `-n 8` | 8 | **0.30–0.48** |
| `-n 8 --bind-to none ./solution 1` | 1 | 0.18–0.19 |

Solution: [`solution.cpp`](generic/01-transform_reduce/solution.cpp).

<details>
<summary>Answers</summary>

- Step 1, 1:
  ```cpp
  R const local_result = std::transform_reduce(
      std::execution::par, local.begin(), local.end(), init, reduce, transform);
  R result;
  MPI_Allreduce(&local_result, &result, 1, mpi_type<R>::value(),
                mpi_op<Reduce>::value(), comm);
  return result;
  ```
  The error, $1.03 \cdot 10^{-12}$, is the error of the midpoint rule, $\frac{h^2}{24} |f'(100) - f'(0)| \approx 1.04 \cdot 10^{-12}$ with $h = 5 \cdot 10^{-6}$. The digits after the 12th change from run to run: TBB divides the work in a different way each time, and the order of the additions changes (Lab 7).
- Step 1, 2: each process adds `init` once, so the sum would be `size * init` too large: the integral would grow by $2 h = 10^{-5}$. `MPI_Allreduce` does not have an `init`: the neutral element is what makes the result not depend on the number of processes.
- Step 2, 1: `0LL`, a `long long`: the result has the type of `init`. The error is
  ```
  error: static assertion failed: mpi_type: no MPI datatype for this type
  error: 'value' is not a member of 'mpi_type<long long int>'
  ```
  the primary template has been used, and the `static_assert` names the problem. The transform is `[](double f) { return f < 0. ? 1 : 0; }`.
- Step 2, 2: `template <> struct mpi_type<long long> { static MPI_Datatype value() { return MPI_LONG_LONG; } };`. Result: `f < 0 at 9946903 points`, the same number with any number of processes and threads: a sum of integers does not depend on the order.
- Step 2, 3: (a) `error: 'value' is not a member of 'mpi_type<long int>'`: `long` and `long long` are two different types, even with the same size, and a full specialization matches only its own type. (b) `integral = 0.30006`, and another number with another launch (`0.300285` with 1 process), without any warning: the sum is an `int`, and each partial sum is truncated (Lab 5, `std::accumulate` with `0`). The trait checks that MPI gets the right type, not that you chose the right type.
- Step 3, 1: `template <> struct mpi_op<Max> { static MPI_Op value() { return MPI_MAX; } };`; without it, `static assertion failed: mpi_op: no MPI operation for this type`. Result: `max |f| = 0.858913`, at $x \approx 1.47$, where $\tan x = 10$. A lambda in place of `Max` gives the same error: each lambda has its own type, so no specialization can match it.
- Step 3, 2: no: if $f < 0$ everywhere, the maximum of $f$ is negative, and `0.` would win. The neutral element of the maximum is `std::numeric_limits<double>::lowest()`.
- Step 4: `-n 1` and `-n 2`: Open MPI binds each process to one core, and TBB sees one CPU: 1 thread, and `-n 2` is at most twice as fast as 1 × 1. `OMP_NUM_THREADS=4` changes nothing: TBB does not read it. `--map-by slot:PE=4`: 4 CPUs for each process, and TBB starts 4 threads by itself. `--bind-to none`: each process sees 8 CPUs, and starts 8 threads: 16 threads on 8 CPUs, against rule 2; here it costs little, and `./solution 4` respects the rule. `-n 8`: with more than 2 processes Open MPI 4.1 binds to the socket, and each process starts 8 threads: 64 threads on 8 CPUs, **twice as slow**, and nothing tells you. `-n 8 --bind-to none ./solution 1` is pure MPI, and fast. `std::thread::hardware_concurrency()` prints 8 in every case: it counts the CPUs of the machine, not those of the process. On the cluster `--bind-to none` is more dangerous: TBB would start one thread for each CPU of the node, 112 for each process (Lab 7, `policies.job`).

</details>

---

## Homework

Each exercise has a difficulty label: **[Easy]**, **[Intermediate]** or **[Hard]**.
- **Sections 1–2**, if you did not finish them in class.
- **[Easy]** — **Two questions on π** (section 1.3). (a) The digits of π with 1 × 1 are not the same as with 8 CPUs. Which result is closer to π? Why? (b) In 1.3 all the combinations take the same time. When would hybrid be better than 8 × 1?
- **[Easy]** — **On the cluster.** A node of the cluster has 112 hardware threads, and PBS gives you only the CPUs you ask for. [`hybrid/02-pi/pi_hybrid.job`](hybrid/02-pi/pi_hybrid.job) asks for
  ```bash
  #PBS -l select=1:ncpus=8:mpiprocs=2:ompthreads=4
  ```
  one chunk with 8 CPUs, 2 MPI processes, and 4 OpenMP threads for each process: PBS writes one line for each MPI process in `$PBS_NODEFILE`, and sets `OMP_NUM_THREADS=4`. The script compiles `solution.cpp`, and runs it three times: with `--map-by slot:PE=$OMP_NUM_THREADS`, with `--bind-to none`, and with neither. Connect to the VPN, log in, and from `~/AMSC-Labs/Labs/2026-27/09-hybrid-generic_mpi/hybrid/02-pi` run `git pull` and `qsub pi_hybrid.job`. When `qstat -u $(whoami)` no longer shows it, read `pi_hybrid.<job id>.out`. Which binding does `--report-bindings` print in the three cases? Which one is faster? Then `qsub -l select=1:ncpus=8:mpiprocs=4:ompthreads=2 pi_hybrid.job` overrides the `#PBS -l select` of the script: try 8 × 1, 4 × 2 and 1 × 8.
- **[Intermediate]** — **The integral in `float`** (section 2). Add `mpi_type<float>` (`MPI_FLOAT`), and compute the integral also with `init = 0.f` and the transform `[](double f) { return float(f); }`. Compare its error with 1 × 1 (`mpirun -n 1 ./solution 1`), 8 × 1 (`mpirun -n 8 --bind-to none ./solution 1`) and 2 × 4 (`mpirun -n 2 --map-by slot:PE=4 ./solution`). Why does the error depend on the number of processes and threads?
- **[Hard]** — **A hybrid matrix-vector product**: the [exercise below](#exercise-a-hybrid-matrix-vector-product).

<details>
<summary>Answers (homework)</summary>

- Two questions on π: (a) with 8 CPUs the error is $9 \cdot 10^{-14}$, with 1 × 1 it is $2.4 \cdot 10^{-13}$. The error of the midpoint rule is about $h^2 = 6 \cdot 10^{-18}$: what we see is the rounding error of the sum. One sum of $4 \cdot 10^8$ terms accumulates more rounding errors than 8 sums of $5 \cdot 10^7$ terms added at the end. As with `std::reduce` in Lab 7, the order of the additions changes the last digits. (b) In 1.3 each process sends one number, so MPI costs nothing, and there is no data to copy. Hybrid is better when the processes exchange a lot of data, or when every process needs a copy of the same data, as `x` in a matrix-vector product: with threads there is one copy for each node. The [Hard] exercise measures it.
- On the cluster: with `--map-by slot:PE=4` each process should be bound to 4 cores, and the 8 threads run on 8 cores. With `--bind-to none` the processes are not bound: the 8 threads can run on any CPU of the node, also on CPUs given to other jobs. Without either, Open MPI 5 binds each process to one core: the 8 threads share 2 cores, and the program should be about 4 times slower. The four combinations should take about the same time, because each process sends only one number. The times change from run to run: the node is shared with other jobs.
- The integral in `float`: the error is $3.5 \cdot 10^{-3}$ with 1 × 1, $1.3 \cdot 10^{-4}$ with 8 × 1, and $2$–$5 \cdot 10^{-5}$ with 2 × 4, different at each run. A `float` has about 7 digits: when the sum is about $2 \cdot 10^5$, each new term of size $0.5$ loses about 2 of its digits. With more processes and threads there are more partial sums, each one smaller, and each one loses less. With `double` the same happens at the 13th digit. The trait made the change of type a single line.

</details>

### Exercise: a hybrid matrix-vector product

In [`hybrid/03-matvec/assignment.cpp`](hybrid/03-matvec/assignment.cpp), rank 0 has a dense $4000 \times 4000$ matrix `A`, stored by rows (the entry $(i, j)$ is `A[i * n + j]`), and a vector `x`. It also computes `y_check`, $A x$ on one process, to check the result. The matrix is divided among the processes by rows, as in the power method of Lab 8, section 2:
```text
          A                 x            y
rank 0 | rows 0 ... 1999 |  |  |   =   | y0 ... y1999    |  <- each process: its rows times all of x
rank 1 | rows 2000 ...   |  |  |       | y2000 ...       |
```
```bash
cd hybrid/03-matvec
mpic++ -Wall -std=c++20 -O3 -fopenmp assignment.cpp -o assignment
OMP_NUM_THREADS=4 mpirun -n 2 --map-by slot:PE=4 ./assignment
```

**Your tasks**:
1. TODO 1–5: send `n` and `x` to all the processes, the rows of `A` with `MPI_Scatterv`, the local product with OpenMP, `y` to rank 0 with `MPI_Gatherv`. To send the rows you need two pairs of `counts` and `displacements`: one in rows, for `y`, and one in numbers, for `A`. Why?
2. Run with 8 × 1, 4 × 2, 2 × 4 and 1 × 8, with the loop of section 1.3. Which part of the time is the product?
3. Why is there no data race in the local product?

✅ **Checkpoint.** (The times change a lot from run to run.)
```
8 x 1, n = 4000: PASSED, time = 0.0707698 s, of which the product on rank 0: 0.00282046 s
4 x 2, n = 4000: PASSED, time = 0.0388131 s, of which the product on rank 0: 0.00421004 s
2 x 4, n = 4000: PASSED, time = 0.0335088 s, of which the product on rank 0: 0.00457467 s
1 x 8, n = 4000: PASSED, time = 0.0175176 s, of which the product on rank 0: 0.00588346 s
```
Solution: [`solution.cpp`](hybrid/03-matvec/solution.cpp).

<details>
<summary>Answers</summary>

- 1: `MPI_Scatterv` counts the numbers it sends, not the rows: process `r` gets `rows[r] * n` numbers of `A`, starting from `first_row[r] * n`. `MPI_Gatherv` receives `rows[r]` numbers of `y`, starting from `first_row[r]`. On the processes other than 0, `x` must be resized to `n` before `MPI_Bcast`: MPI writes into the vector, it does not resize it.
- 2: the product is a small part of the time: most of it is spent sending the $1.6 \cdot 10^7$ numbers of `A` (128 MB) from rank 0, and `x` to every process. With fewer processes there are fewer messages, and the total time tends to go down: 1 × 8 only copies `A` into `local_A`, inside one process. The product alone is faster with more processes, but it is not what costs. This is why real codes build the rows of each process on that process, and do not send the matrix (see the `README.md` of [`MPI/MatrixVectorProduct`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel/MPI/MatrixVectorProduct)).
- 3: each thread computes whole rows, and writes only its own `local_y[i]`: as `vmult_parallel` in Lab 7. The sum along a row is in a local variable `yi`, private to each thread.

</details>

**Further reading**: in [`AMSC-CodeExamples/Examples/src/Parallel`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel): [`MPI/Simpson`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel/MPI/Simpson) and its hybrid version [`OpenMP/SimpsonHybrid`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel/OpenMP/SimpsonHybrid), [`MPI/MatrixVectorProduct`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel/MPI/MatrixVectorProduct), whose `README.md` explains the binding of a hybrid program, [`MPI/PMatrix`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel/MPI/PMatrix), a class template for a distributed matrix, and [`Utilities/mpi_utils.hpp`](https://github.com/HPC-Courses/AMSC-CodeExamples/tree/AMSC/Examples/src/Parallel/Utilities); the options `--map-by` and `--bind-to` in the [`mpirun` manual](https://www.open-mpi.org/doc/v4.1/man1/mpirun.1.php). [RookieHPC](https://rookiehpc.github.io/) has a page for each MPI and OpenMP function.
