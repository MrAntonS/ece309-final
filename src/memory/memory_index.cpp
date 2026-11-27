#include "memory/memory_index.h"

#include <algorithm>
#include <utility>
#include <vector>

MemoryIndex::~MemoryIndex() { clear(); }

bool MemoryIndex::insert(MemoryRecord rec) {
    Node** link = &root_;
    while (*link != nullptr) {
        if (rec.id == (*link)->rec.id) return false;
        link = rec.id < (*link)->rec.id ? &(*link)->left : &(*link)->right;
    }
    *link = new Node{std::move(rec), nullptr, nullptr};
    ++count_;
    return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    const Node* node = root_;
    while (node != nullptr) {
        if (id == node->rec.id) return &node->rec;
        node = id < node->rec.id ? node->left : node->right;
    }
    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    Node** link = &root_;
    while (*link != nullptr && (*link)->rec.id != id) {
        link = id < (*link)->rec.id ? &(*link)->left : &(*link)->right;
    }
    if (*link == nullptr) return false;
    Node* victim = *link;
    if (victim->left == nullptr || victim->right == nullptr) {
        *link = victim->left != nullptr ? victim->left : victim->right;
        delete victim;
    } else {
        Node** successor_link = &victim->right;
        while ((*successor_link)->left != nullptr)
            successor_link = &(*successor_link)->left;
        Node* successor = *successor_link;
        victim->rec = std::move(successor->rec);
        *successor_link = successor->right;
        delete successor;
    }
    --count_;
    return true;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    if (root_ == nullptr) return 0;
    std::size_t maximum = 0;
    std::vector<std::pair<const Node*, std::size_t>> stack{{root_, 1}};
    while (!stack.empty()) {
        const auto entry = stack.back();
        stack.pop_back();
        maximum = std::max(maximum, entry.second);
        if (entry.first->left) stack.emplace_back(entry.first->left, entry.second + 1);
        if (entry.first->right) stack.emplace_back(entry.first->right, entry.second + 1);
    }
    return maximum;
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    std::vector<const Node*> stack;
    const Node* current = root_;
    while (current != nullptr || !stack.empty()) {
        while (current != nullptr) {
            stack.push_back(current);
            current = current->left;
        }
        current = stack.back();
        stack.pop_back();
        fn(current->rec);
        current = current->right;
    }
}

void MemoryIndex::clear() {
    std::vector<Node*> stack;
    if (root_ != nullptr) stack.push_back(root_);
    while (!stack.empty()) {
        Node* node = stack.back();
        stack.pop_back();
        if (node->left != nullptr) stack.push_back(node->left);
        if (node->right != nullptr) stack.push_back(node->right);
        delete node;
    }
    root_ = nullptr;
    count_ = 0;
}
