#include <iostream>
#include <vector>
#include <cassert>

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

	for (std::size_t stage = 2; stage <= arr.size(); stage *= 2) {
		for (std::size_t dist = stage / 2; dist > 0; dist /= 2) {
			for (std::size_t low = 0; low < arr.size(); low += 2 * dist) {
				const bool ascending = (low & stage) == 0;
				for (std::size_t i = low; i < low + dist; ++i) {
					if (ascending == (arr[i + dist] < arr[i]))
						std::swap(arr[i], arr[i + dist]);
				}
			}
		}
	}
}

void print_test(std::vector<int> arr) {
	for (int i: arr) std::cout << i << ' ';
	std::cout << " -> ";
	bitonic_sort(arr);
	for (int i: arr) std::cout << ' ' << i;
	std::cout << '\n';
}

int main() {
	print_test({1, 2, 3, 4, 5, 6, 7, 8});
	print_test({8, 7, 6, 5, 4, 3, 2, 1});
	print_test({2, 3, 4, 5, 6, 7, 8, 1});
	print_test({2, 1, 4, 7, 6, 8, 5, 1});
	print_test({});
	print_test({1});
	print_test({2, 1});
	print_test({3, 2, 4, 1});
}
