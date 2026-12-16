#ifndef Registrar_h
#define Registrar_h

#include <stdint.h>

namespace mb {

/**
 * @brief CRTP mixin that auto-registers every instance of T in a static array.
 *
 * Usage:
 *   class MyThing : public Registrar<MyThing, 16> { ... };
 *
 * On construction each instance registers itself.  Destruction is NOT handled
 * (embedded targets typically never destroy objects; add a deregister() if needed).
 *
 * @tparam T    The concrete subclass (CRTP pattern).
 * @tparam MAX  Maximum number of instances.  Excess instances are silently ignored.
 */
template<typename T, uint8_t MAX = 16>
class Registrar {
protected:
    Registrar() {
        if (_s_count < MAX) {
            _s_instances[_s_count++] = static_cast<T*>(this);
        }
    }

public:
    // -------------------------------------------------------
    // Static accessors
    // -------------------------------------------------------

    /** Returns a pointer to the flat instance array (length = count()). */
    static T** getAll() { return _s_instances; }

    /** Number of registered instances. */
    static uint8_t count() { return _s_count; }

    /** Returns instance at index i, or nullptr if out of range. */
    static T* get(uint8_t i) {
        return (i < _s_count) ? _s_instances[i] : nullptr;
    }

private:
    static T*      _s_instances[MAX];
    static uint8_t _s_count;
};

// Out-of-class static member definitions
template<typename T, uint8_t MAX>
T* Registrar<T, MAX>::_s_instances[MAX] = { nullptr };

template<typename T, uint8_t MAX>
uint8_t Registrar<T, MAX>::_s_count = 0;

} // namespace mb

#endif
