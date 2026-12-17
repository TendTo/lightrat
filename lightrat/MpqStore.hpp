/**
 * @author TendTo (https://github.com/TendTo)
 * @copyright 2026 lightrat
 * @licence Apache License 2.0
 * @file
 * MpqStore class.
 */
#pragma once

#include <gmp.h>

#include <cassert>
#include <cstddef>
#include <deque>
#include <type_traits>

#ifdef LIGHTRAT_THREAD_SAFE
#include <mutex>
#endif

namespace lightrat {

/**
 * Store for GMP `mpq_t` objects.
 * The store allocates `mpq_t` objects on demand and maintains a free list of
 * returned objects for reuse. The store is a singleton and is accessed through
 * the static `alloc()`, `free()`, and `clear()` methods.
 * If `LIGHTRAT_THREAD_SAFE` is defined, every operation on the store is guarded by a mutex.
 * @note The store retains ownership of an `mpq_t` returned by `alloc()`.
 * Call `free()` when the object is no longer in use.
 * @note The singleton is intentionally never destroyed, so that Rational objects with static storage duration
 * can still return their GMP values to the store while the program is exiting.
 */
class MpqStore {
 private:
  /**
   * Lightweight wrapper around the mpq_t struct, ensuring [RAII](https://en.cppreference.com/cpp/language/raii).
   * The goal is to reserve the bare minimum memory we will need when initializing the mpq_t.
   */
  struct mpq_wrapper {
    mpq_t q;  ///< The GMP rational value managed by this wrapper.
    /**
     * Initialize the rational in canonical form with a denominator of one.
     * The numerator and denominator are preallocated with 64 bits of storage,
     * and the denominator is initialized to one, since a 32-bit denominator would be stored as an integer pair
     * in the Rational class.
     */
    mpq_wrapper() : q{} {
      mpz_init2(mpq_numref(q), 64);
      mpz_init2(mpq_denref(q), 64);
      mpz_set_ui(mpq_denref(q), 1UL);
    }
    /** Release the GMP storage associated with the rational value. */
    ~mpq_wrapper() { mpq_clear(q); }
  };
  /**
   * An allocated rational value together with a link to the next free value.
   * The `next` pointer is `nullptr` while the link is in use.
   */
  struct mpq_link_t {
    mpq_wrapper mpq{};          ///< The GMP rational value returned to the caller.
    mpq_link_t* next{nullptr};  ///< Pointer to the next free link in the pool.
  };

  // free() converts the mpq_ptr returned by alloc() back to its mpq_link_t with a reinterpret_cast.
  // That is only valid if the mpq_t is the first member of mpq_wrapper, which is the first member of mpq_link_t,
  // and both are standard layout, making the three pointers interconvertible.
  static_assert(std::is_standard_layout_v<mpq_wrapper>, "mpq_wrapper must be standard layout");
  static_assert(std::is_standard_layout_v<mpq_link_t>, "mpq_link_t must be standard layout");
  static_assert(offsetof(mpq_wrapper, q) == 0, "the mpq_t must be the first member of mpq_wrapper");
  static_assert(offsetof(mpq_link_t, mpq) == 0, "mpq_wrapper must be the first member of mpq_link_t");
  // Rational stores the pointer returned by alloc() with its least significant bit set as a tag
  static_assert(alignof(mpq_link_t) >= 2, "the least significant bit of the address must be free for the tag");

 public:
  /**
   * Allocate a GMP rational value from the store.
   * A returned value remains owned by the store and must be returned with
   * `free()` when it is no longer in use.
   * @return A pointer to an allocated GMP rational value.
   */
  static mpq_ptr alloc() {
    MpqStore& store = instance();
#ifdef LIGHTRAT_THREAD_SAFE
    std::lock_guard<std::mutex> lock(store.mtx);
#endif
    if (store.pool != nullptr) {  // There are free mpq_link_t objects in the pool
      mpq_link_t* tmp = store.pool;
      mpq_ptr r = tmp->mpq.q;
      store.pool = tmp->next;
#ifndef NDEBUG
      tmp->next = nullptr;  // sanity check: when returned it should still be nullptr
#endif
      return r;
    }
    // There are no free mpq_link_t objects in the pool, so we need to allocate a new one
    return store.store.emplace_back().mpq.q;
  }

  /**
   * Return a GMP rational value to the store.
   * @pre `q` must have been returned by `alloc()` and must not already have been returned with `free()`.
   * @param q The GMP rational value to return to the store.
   */
  static void free(mpq_ptr q) {
    MpqStore& store = instance();  // Return the mpq to the pool
#ifdef LIGHTRAT_THREAD_SAFE
    std::lock_guard<std::mutex> lock(store.mtx);
#endif
    auto* const obj = reinterpret_cast<mpq_link_t*>(q);
    assert(obj->next == nullptr);
    obj->next = store.pool;
    store.pool = obj;
  }

  /**
   * Release all rational values held by the store.
   * Pointers previously returned by `alloc()` become invalid after this call.
   * @warning Only call this function when no Rational holding a GMP value is alive,
   * since all of them would be left with a dangling pointer.
   */
  static void clear() {
    MpqStore& store = instance();
#ifdef LIGHTRAT_THREAD_SAFE
    std::lock_guard<std::mutex> lock(store.mtx);
#endif
    store.store.clear();
    store.pool = nullptr;
  }

 private:
  /**
   * Return the singleton store instance.
   * The instance is allocated on first use and deliberately leaked:
   * destroying it at exit would invalidate the store
   * while Rational objects with static storage duration may still need to return their GMP values to it.
   * @return A reference to the singleton store instance.
   */
  static MpqStore& instance() {
    static MpqStore* const instance = new MpqStore();
    return *instance;
  }

  /** Construct an empty store. */
  MpqStore() : store{}, pool{nullptr} {}

  std::deque<mpq_link_t>
      store;         ///< Storage for allocated rational values.
                     ///< A deque is used so that adding elements does not invalidate pointers to existing elements.
  mpq_link_t* pool;  ///< Pointer to the first free link in the pool.
#ifdef LIGHTRAT_THREAD_SAFE
  std::mutex mtx;  ///< Mutex for thread safety when allocating and freeing rational values.
#endif
};

}  // namespace lightrat
