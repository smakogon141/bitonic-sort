#include <iostream>
#include <vector>
#include <algorithm>
#include <chrono>
#include <random>
#include <cassert>
#include <mpi.h>

int log2i(int n) {
	assert(n > 0);
	int k = 0;
	while (n > 1) {
		n >>= 1;
		k += 1;
	}
	return k;
}

void bitonic_sort(std::vector<int>& arr) {
	// TODO: remove and allow non-power-of-2 inputs
	if (arr.size() <= 1) return;
	const int k = log2i(arr.size());
	assert(arr.size() == std::size_t{1} << k);

	// does not improve the performance. TODO: fix that
	#pragma omp parallel
	{
		for (std::size_t stage = 2; stage <= arr.size(); stage *= 2) {
			for (std::size_t dist = stage / 2; dist > 0; dist /= 2) {
				//const std::size_t mask = dist - 1;
				#pragma omp for schedule(static)
				for (std::size_t low = 0; low < arr.size(); low += 2 * dist) {
					const bool ascending = (low & stage) == 0;
					for (std::size_t i = low; i < low + dist; ++i) {
						if (ascending == (arr[i + dist] < arr[i]))
							std::swap(arr[i], arr[i + dist]);
					}
				}
				// 25% worse performance
				//for (std::size_t p = 0; p < arr.size() / 2; ++p) {
				//	const std::size_t i = ((p & ~mask) << 1) | (p & mask);
				//	const bool ascending = (i & stage) == 0;
				//	if (ascending == (arr[i + dist] < arr[i]))
				//		std::swap(arr[i], arr[i + dist]);
				//}
			}
		}
	}
}

void bitonic_sort_parallel(std::vector<int>& arr) {
	int rank, mpi_size;
	MPI_Comm_rank(MPI_COMM_WORLD, &rank);
	MPI_Comm_size(MPI_COMM_WORLD, &mpi_size);

	// Take arr.size() for rank 0 and broadcast it for everyone. This allows
	// only passing arr to rank 0 instead of passing it to every process.
	unsigned long long n = (rank == 0) ? arr.size() : 0;
	MPI_Bcast(&n, 1, MPI_UNSIGNED_LONG_LONG, 0, MPI_COMM_WORLD);

	if (n <= 1) return;
	const int k = log2i(n);

	// TODO: remove and allow non-power-of-2 inputs
	if (n != std::size_t{1} << k) {
		if (rank == 0) std::cerr << "Only power-of-two arr.size() is supported.\n";
		MPI_Abort(MPI_COMM_WORLD, 1);
	}
	// TODO: remove and allow non-power-of-two MPI process counts
	if ((mpi_size & (mpi_size - 1)) != 0) {
		if (rank == 0)
			std::cerr << "Only power-of-two number of MPI processes is supported.\n";
		MPI_Abort(MPI_COMM_WORLD, 1);
	}

	// TODO: n processes is too much, use less
	const int mpi_size_active = std::min<unsigned long long>(mpi_size, n);
	MPI_Comm comm;
	MPI_Comm_split(MPI_COMM_WORLD, (rank < mpi_size_active) ? 0 : MPI_UNDEFINED,
	               rank, &comm);
    if (comm == MPI_COMM_NULL) return; // return in excluded processes

	const std::size_t chunk_size = n / mpi_size_active;
	std::vector<int> chunk(chunk_size);
	MPI_Scatter(
		rank == 0 ? arr.data() : nullptr, chunk_size, MPI_INT,
		chunk.data(),                     chunk_size, MPI_INT,
		0, comm
	);
	bitonic_sort(chunk);

	for (int stage = 2; stage <= mpi_size_active; stage *= 2) {
		for (int dist = stage / 2; dist > 0; dist /= 2) {
			const int partner = rank ^ dist;
			std::vector<int> other(chunk_size);
			MPI_Sendrecv(
				chunk.data(), chunk_size, MPI_INT, partner, 0,
				other.data(), chunk_size, MPI_INT, partner, 0,
				comm, MPI_STATUS_IGNORE
			);

			const bool ascending = (rank & stage) == 0;
			const bool take_low = (ascending == (rank < partner));

			//if (take_low) {
			//	std::size_t i = 0;
			//	while (i < chunk_size && chunk[i] <= other[chunk_size - i - 1])
			//		++i;
			//	for (; i < chunk_size; ++i)
			//		chunk[i] = other[chunk_size - i - 1];
			//} else {
			//	std::size_t i = 0;
			//	while (i < chunk_size && other[i] <= chunk[chunk_size - i - 1])
			//		++i;
			//	for (; i < chunk_size; ++i)
			//		chunk[chunk_size - i - 1] = other[i];
			//}
			//// does not improve the performance. TODO: fix that
			//#pragma omp parallel
			//{
			//	for (std::size_t dist = chunk_size / 2; dist > 0; dist /= 2) {
			//		#pragma omp for schedule(static)
			//		for (std::size_t low = 0; low < chunk_size; low += 2 * dist) {
			//			for (std::size_t i = low; i < low + dist; ++i) {
			//				if (chunk[i + dist] < chunk[i])
			//					std::swap(chunk[i], chunk[i + dist]);
			//			}
			//		}
			//	}
			//}

			std::vector<int> merged(chunk_size);
			if (take_low) {
				std::size_t i = 0, j = 0;
				for (std::size_t out = 0; out < chunk_size; ++out) {
					if (j == other.size()
					            || (i < chunk.size() && chunk[i] <= other[j])
					)    merged[out] = chunk[i++];
					else merged[out] = other[j++];
				}
			} else {
				std::size_t i = chunk_size, j = chunk_size;
				for (std::size_t out = chunk_size; out > 0; --out) {
					if (j == 0 || (i > 0 && chunk[i - 1] > other[j - 1])
					)    merged[out - 1] = chunk[--i];
					else merged[out - 1] = other[--j];
				}
			}
			chunk = std::move(merged);
		}
	}
	MPI_Gather(
		chunk.data(),                     chunk_size, MPI_INT,
		rank == 0 ? arr.data() : nullptr, chunk_size, MPI_INT,
		0, comm
	);
}

void print_test(std::vector<int> arr) {
	int rank;
	MPI_Comm_rank(MPI_COMM_WORLD, &rank);

	if (rank == 0) {
		for (int i: arr) std::cout << i << ' ';
		std::cout << " -> ";
	}
	bitonic_sort_parallel(arr);
	if (rank == 0) {
		for (int i: arr) std::cout << ' ' << i;
		std::cout << '\n';
	}
}

void random_fill(std::vector<int>& arr, std::uint_fast32_t seed) {
	std::mt19937 rng(seed);
	std::uniform_int_distribution<int> dist(-1'000'000, 1'000'000);
	for (int& x : arr) x = dist(rng);
}

int main() {
	MPI_Init(nullptr, nullptr);
	print_test({1, 2, 3, 4, 5, 6, 7, 8});
	print_test({8, 7, 6, 5, 4, 3, 2, 1});
	print_test({2, 3, 4, 5, 6, 7, 8, 1});
	print_test({2, 1, 4, 7, 6, 8, 5, 1});
	print_test({});
	print_test({1});
	print_test({2, 1});
	print_test({3, 2, 4, 1});

	int rank;
	MPI_Comm_rank(MPI_COMM_WORLD, &rank);

	std::vector<int> arr;
	if (rank == 0) {
		arr.resize(1024 * 1024);
		for (int seed = 0; seed < 0; ++seed) {
			random_fill(arr, seed);
			const auto start = MPI_Wtime();
			bitonic_sort(arr);
			const auto elapsed = MPI_Wtime() - start;
			const bool success = std::is_sorted(arr.begin(), arr.end());
			std::cout << "Random fill, n=" << arr.size() << ", seed=" << seed << ": "
			          << (success ? "passed" : "failed");
			std::cout << " (" << elapsed << ")\n";
		}
	}
	for (int seed = 0; seed < 5; ++seed) {
		if (rank == 0) random_fill(arr, seed);

		MPI_Barrier(MPI_COMM_WORLD);
		const auto start = MPI_Wtime();
		bitonic_sort_parallel(arr);
		const auto elapsed = MPI_Wtime() - start;
		MPI_Barrier(MPI_COMM_WORLD);
		double max_time = 0.0;
		MPI_Reduce(&elapsed, &max_time, 1, MPI_DOUBLE, MPI_MAX,
		           0, MPI_COMM_WORLD);

		if (rank == 0) {
			const bool success = std::is_sorted(arr.begin(), arr.end());
			std::cout << "Random fill, n=" << arr.size() << ", seed=" << seed << ": "
			          << (success ? "passed" : "failed");
			std::cout << " (" << max_time << ")\n";
		}
	}

	MPI_Finalize();
}
