#ifndef DATASTORE_H
#define DATASTORE_H

#include <memory>
#include <mutex>
#include <vector>

template <typename T>
class DataStore {
public:
    void add(const std::shared_ptr<T>& item) {
        std::lock_guard<std::mutex> lock(mutex_);
        items_.push_back(item);
    }

    std::vector<std::shared_ptr<T>> getAll() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return items_;
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return items_.size();
    }

private:
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<T>> items_;
};

#endif
