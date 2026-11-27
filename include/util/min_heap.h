#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

template <typename T, typename Less = std::less<T>>
class MinHeap {
public:
    explicit MinHeap(Less less = Less()) : less_(std::move(less)) {}

    void push(T value) {
        data_.push_back(std::move(value));
        sift_up(data_.size() - 1);
    }

    const T& top() const {
        if (data_.empty()) throw std::out_of_range("MinHeap::top: empty heap");
        return data_.front();
    }

    T pop() {
        if (data_.empty()) throw std::out_of_range("MinHeap::pop: empty heap");

        T result = std::move(data_.front());
        if (data_.size() == 1) {
            data_.pop_back();
            return result;
        }

        data_.front() = std::move(data_.back());
        data_.pop_back();
        sift_down(0);
        return result;
    }

    std::size_t size() const noexcept { return data_.size(); }
    bool empty() const noexcept { return data_.empty(); }
    void clear() noexcept { data_.clear(); }

private:
    void sift_up(std::size_t index) {
        while (index > 0) {
            const std::size_t parent = (index - 1) / 2;
            if (!less_(data_[index], data_[parent])) break;
            std::swap(data_[index], data_[parent]);
            index = parent;
        }
    }

    void sift_down(std::size_t index) {
        const std::size_t count = data_.size();
        while (index < count / 2) {
            const std::size_t left = 2 * index + 1;
            if (left >= count) break;
            const std::size_t right = left + 1;
            std::size_t smallest = left;
            if (right < count && less_(data_[right], data_[left])) smallest = right;
            if (!less_(data_[smallest], data_[index])) break;
            std::swap(data_[index], data_[smallest]);
            index = smallest;
        }
    }

    std::vector<T> data_;
    Less less_;
};

template <typename T, typename Less = std::less<T>>
std::vector<T> top_k(const std::vector<T>& items, std::size_t k, Less less = Less()) {
    if (k == 0 || items.empty()) return {};
    MinHeap<T, Less> heap(less);
    for (const T& item : items) {
        if (heap.size() < k) {
            heap.push(item);
        } else if (less(heap.top(), item)) {
            heap.pop();
            heap.push(item);
        }
    }

    std::vector<T> result;
    result.reserve(heap.size());
    while (!heap.empty()) result.push_back(heap.pop());
    std::reverse(result.begin(), result.end());
    return result;
}
