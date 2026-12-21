#ifndef tempest_core_optional_hpp
#define tempest_core_optional_hpp

#include <tempest/api.hpp>
#include <tempest/functional.hpp>
#include <tempest/memory.hpp>
#include <tempest/type_traits.hpp>

namespace tempest
{
    struct TEMPEST_API nullopt_t
    {
        explicit constexpr nullopt_t() noexcept = default;
    };

    inline constexpr nullopt_t nullopt{};

    template <typename T>
    struct optional_traits
    {
        static constexpr bool has_sentinel = false;
    };

    template <typename T>
    concept has_optional_sentinel =
        !is_reference_v<T> && is_trivially_copyable_v<T> && optional_traits<T>::has_sentinel &&
        requires(const T& value) {
            { optional_traits<T>::invalid_value() } noexcept;
            { optional_traits<T>::is_valid(value) } noexcept;
        } && is_same_v<decltype(optional_traits<T>::invalid_value()), T> &&
        is_same_v<decltype(optional_traits<T>::is_valid(declval<const T&>())), bool>;

    template <typename T>
    class optional;

    template <typename T>
    struct is_optional : false_type
    {
    };

    template <typename T>
    struct is_optional<optional<T>> : true_type
    {
    };

    namespace detail
    {
        // clang-format off
        template <typename T, typename U>
        using allow_direct_conversion = bool_constant<
            conjunction_v<
                negation<is_same<remove_cvref_t<U>, optional<T>>>,
                negation<is_same<remove_cvref_t<U>, in_place_t>>,
                negation<
                    conjunction<is_same<remove_cv_t<U>, bool>,
                    is_specialization<remove_cvref_t<U>, optional>>>,
                is_constructible<T, U>
            >>;
        // clang-format on

        template <typename T, bool HasSentinel>
        class optional_storage;

        template <typename T>
        class optional_storage<T, false>
        {
          public:
            constexpr optional_storage() noexcept = default;
            constexpr optional_storage(const optional_storage&) = delete;
            constexpr optional_storage(optional_storage&&) = delete;
            constexpr ~optional_storage() noexcept
            {
            }

            constexpr auto operator=(const optional_storage&) -> optional_storage& = delete;
            constexpr auto operator=(optional_storage&&) -> optional_storage& = delete;

            [[nodiscard]] constexpr auto has_value() const noexcept -> bool
            {
                return _has_value;
            }

            [[nodiscard]] constexpr auto value_ptr() noexcept -> T*
            {
                return &_data.value;
            }

            [[nodiscard]] constexpr auto value_ptr() const noexcept -> const T*
            {
                return &_data.value;
            }

            template <typename... Args>
            constexpr auto construct(Args&&... args) noexcept(is_nothrow_constructible_v<T, Args...>) -> T&
            {
                [[maybe_unused]] auto* constructed =
                    tempest::construct_at(&_data.value, tempest::forward<Args>(args)...);
                _has_value = true;
                return _data.value;
            }

            constexpr void reset() noexcept(is_nothrow_destructible_v<T>)
            {
                if (_has_value)
                {
                    tempest::destroy_at(&_data.value);
                    _has_value = false;
                }
            }

          private:
            union impl {
                T value;
                char c;

                constexpr impl() noexcept : c{'c'}
                {
                }

                constexpr ~impl()
                {
                }
            } _data;

            bool _has_value = false;
        };

        template <typename T>
        class optional_storage<T, true>
        {
          public:
            constexpr optional_storage() noexcept = default;
            constexpr optional_storage(const optional_storage&) noexcept = default;
            constexpr optional_storage(optional_storage&&) noexcept = default;
            constexpr ~optional_storage() noexcept = default;

            constexpr auto operator=(const optional_storage&) noexcept -> optional_storage& = default;
            constexpr auto operator=(optional_storage&&) noexcept -> optional_storage& = default;

            [[nodiscard]] constexpr auto has_value() const noexcept -> bool
            {
                return optional_traits<T>::is_valid(_value);
            }

            [[nodiscard]] constexpr auto value_ptr() noexcept -> T*
            {
                return &_value;
            }

            [[nodiscard]] constexpr auto value_ptr() const noexcept -> const T*
            {
                return &_value;
            }

            template <typename... Args>
            constexpr auto construct(Args&&... args) noexcept(is_nothrow_constructible_v<T, Args...>) -> T&
            {
                _value = T(tempest::forward<Args>(args)...);
                return _value;
            }

            constexpr void reset() noexcept
            {
                _value = optional_traits<T>::invalid_value();
            }

          private:
            T _value = optional_traits<T>::invalid_value();
        };
    } // namespace detail

    template <typename T>
    class optional
    {
      public:
        using value_type = T;
        using iterator = T*;
        using const_iterator = const T*;

        constexpr optional() noexcept = default;
        constexpr optional(nullopt_t) noexcept;

        constexpr optional(const optional& other)
            requires has_optional_sentinel<T>
        = default;
        constexpr optional(const optional& other)
            requires(!has_optional_sentinel<T>);

        constexpr optional(optional&& other) noexcept
            requires has_optional_sentinel<T>
        = default;
        constexpr optional(optional&& other) noexcept(is_nothrow_move_constructible_v<T> &&
                                                      is_nothrow_destructible_v<T>)
            requires(!has_optional_sentinel<T>);

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional(const optional<U>& other);

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional(optional<U>&& other);

        template <typename U = remove_cvref_t<T>>
            requires(detail::allow_direct_conversion<T, U>::value)
        constexpr optional(U&& value);

        constexpr ~optional() noexcept
            requires has_optional_sentinel<T>
        = default;

        ~optional() noexcept(is_nothrow_destructible_v<T>)
            requires(!has_optional_sentinel<T>)
        {
            _storage.reset();
        }

        optional& operator=(nullopt_t) noexcept(is_nothrow_destructible_v<T>);

        constexpr optional& operator=(const optional& other)
            requires has_optional_sentinel<T>
        = default;
        constexpr optional& operator=(const optional& other)
            requires(!has_optional_sentinel<T>);

        constexpr optional& operator=(optional&& other) noexcept
            requires has_optional_sentinel<T>
        = default;
        constexpr optional& operator=(optional&& other) noexcept(is_nothrow_move_assignable_v<T> &&
                                                                 is_nothrow_move_constructible_v<T> &&
                                                                 is_nothrow_destructible_v<T>)
            requires(!has_optional_sentinel<T>);

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional& operator=(const optional<U>& other);

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional& operator=(optional<U>&& other);

        template <typename U = T>
            requires(is_constructible_v<T, U>)
        constexpr optional& operator=(U&& value);

        constexpr iterator begin() noexcept;
        constexpr const_iterator begin() const noexcept;
        constexpr const_iterator cbegin() const noexcept;

        constexpr iterator end() noexcept;
        constexpr const_iterator end() const noexcept;
        constexpr const_iterator cend() const noexcept;

        constexpr T& value() &;
        constexpr const T& value() const&;

        constexpr T&& value() &&;
        constexpr const T&& value() const&&;

        template <typename U>
        constexpr T value_or(U&& default_value) const&;

        template <typename U>
        constexpr T value_or(U&& default_value) &&;

        constexpr T* operator->() noexcept;
        constexpr const T* operator->() const noexcept;

        constexpr T& operator*() & noexcept;
        constexpr const T& operator*() const& noexcept;

        constexpr T&& operator*() && noexcept;
        constexpr const T&& operator*() const&& noexcept;

        constexpr explicit operator bool() const noexcept;
        constexpr bool has_value() const noexcept;

        constexpr void reset() noexcept(is_nothrow_destructible_v<T>);
        constexpr void swap(optional& other) noexcept(is_nothrow_swappable_v<T>);

        template <typename... Ts>
        constexpr T& emplace(Ts&&... args) noexcept(is_nothrow_constructible_v<T, Ts...> &&
                                                    is_nothrow_destructible_v<T>);

        template <typename Fn>
            requires invocable<Fn, T&> && is_optional<invoke_result_t<Fn, T&>>::value
        constexpr auto and_then(Fn&& fn) &;

        template <typename Fn>
            requires invocable<Fn, const T&> && is_optional<invoke_result_t<Fn, const T&>>::value
        constexpr auto and_then(Fn&& fn) const&;

        template <typename Fn>
            requires invocable<Fn, T&&> && is_optional<invoke_result_t<Fn, T&&>>::value
        constexpr auto and_then(Fn&& fn) &&;

        template <typename Fn>
            requires invocable<Fn, const T&&> && is_optional<invoke_result_t<Fn, const T&&>>::value
        constexpr auto and_then(Fn&& fn) const&&;

        template <typename Fn>
            requires(is_invocable<Fn, T&>::value && !is_void_v<invoke_result_t<Fn, T&>> &&
                     !is_reference_v<invoke_result_t<Fn, T&>>)
        constexpr auto transform(Fn&& fn) & -> optional<invoke_result_t<Fn, T&>>;

        template <typename Fn>
            requires(is_invocable<Fn, const T&>::value && !is_void_v<invoke_result_t<Fn, const T&>> &&
                     !is_reference_v<invoke_result_t<Fn, const T&>>)
        constexpr auto transform(Fn&& fn) const& -> optional<invoke_result_t<Fn, const T&>>;

        template <typename Fn>
            requires(is_invocable<Fn, T &&>::value && !is_void_v<invoke_result_t<Fn, T &&>> &&
                     !is_reference_v<invoke_result_t<Fn, T &&>>)
        constexpr auto transform(Fn&& fn) && -> optional<invoke_result_t<Fn, T&&>>;

        template <typename Fn>
            requires(is_invocable<Fn, const T &&>::value && !is_void_v<invoke_result_t<Fn, const T &&>> &&
                     !is_reference_v<invoke_result_t<Fn, const T &&>>)
        constexpr auto transform(Fn&& fn) const&& -> optional<invoke_result_t<Fn, const T&&>>;

        template <typename Fn>
            requires invocable<Fn> && is_same_v<remove_cvref_t<invoke_result_t<Fn>>, optional<T>>
        constexpr optional or_else(Fn&& f) const&;

        template <typename Fn>
            requires invocable<Fn> && is_same_v<remove_cvref_t<invoke_result_t<Fn>>, optional<T>>
        constexpr optional or_else(Fn&& f) &&;

      private:
        detail::optional_storage<T, has_optional_sentinel<T>> _storage;
    };

    template <typename T>
    class optional<T&>
    {
      public:
        using value_type = T&;
        using iterator = T*;
        using const_iterator = const T*;

        constexpr optional() noexcept = default;
        constexpr optional(nullopt_t) noexcept;
        constexpr optional(const optional& other);
        constexpr optional(optional&& other) noexcept;

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional(const optional<U>& other);

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional(optional<U>&& other);

        template <typename U = T>
            requires(is_constructible_v<T, U>)
        constexpr optional(U&& value);

        ~optional() noexcept = default;

        constexpr optional& operator=(nullopt_t) noexcept;
        constexpr optional& operator=(const optional& other);
        constexpr optional& operator=(optional&& other) noexcept;

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional& operator=(const optional<U>& other);

        template <typename U>
            requires(is_convertible_v<U, T>)
        constexpr optional& operator=(optional<U>&& other);

        template <typename U = T>
            requires(is_constructible_v<T, U>)
        constexpr optional& operator=(U&& value);

        constexpr iterator begin() noexcept;
        constexpr const_iterator begin() const noexcept;
        constexpr const_iterator cbegin() const noexcept;

        constexpr iterator end() noexcept;
        constexpr const_iterator end() const noexcept;
        constexpr const_iterator cend() const noexcept;

        constexpr T& value() &;
        constexpr const T& value() const&;

        constexpr T&& value() &&;
        constexpr const T&& value() const&&;

        template <typename U>
        constexpr T value_or(U&& default_value) const&;

        template <typename U>
        constexpr T value_or(U&& default_value) &&;

        constexpr T* operator->() noexcept;
        constexpr const T* operator->() const noexcept;

        constexpr T& operator*() & noexcept;
        constexpr const T& operator*() const& noexcept;

        constexpr T&& operator*() && noexcept;
        constexpr const T&& operator*() const&& noexcept;

        constexpr explicit operator bool() const noexcept;
        constexpr bool has_value() const noexcept;

        constexpr void reset() noexcept;
        constexpr void swap(optional& other) noexcept;

      private:
        T* _ref;
    };

    inline constexpr nullopt_t none()
    {
        return nullopt;
    }

    template <typename T>
    inline constexpr optional<decay_t<T>> some(T&& value) noexcept(is_nothrow_move_constructible_v<T>)
    {
        return optional<decay_t<T>>(move(value));
    }

    template <typename T, typename... Ts>
    inline constexpr optional<decay_t<T>> some(Ts&&... ts) noexcept(is_nothrow_constructible_v<T, Ts...>)
    {
        return optional<decay_t<T>>(forward<Ts>(ts)...);
    }

    template <typename T>
    inline constexpr optional<decay_t<T>> make_optional(T&& value) noexcept(is_nothrow_move_constructible_v<T>)
    {
        return optional<decay_t<T>>(move(value));
    }

    template <typename T, typename... Ts>
    inline constexpr optional<decay_t<T>> make_optional(Ts&&... ts) noexcept(is_nothrow_constructible_v<T, Ts...>)
    {
        return optional<decay_t<T>>(forward<Ts>(ts)...);
    }

    template <typename T>
    inline constexpr optional<T>::optional(nullopt_t) noexcept
    {
    }

    template <typename T>
    inline constexpr optional<T>::optional(const optional& other)
        requires(!has_optional_sentinel<T>)
    {
        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(*other._storage.value_ptr());
        }
    }

    template <typename T>
    inline constexpr optional<T>::optional(optional&& other) noexcept(is_nothrow_move_constructible_v<T> &&
                                                                      is_nothrow_destructible_v<T>)
        requires(!has_optional_sentinel<T>)
    {
        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(tempest::move(*other._storage.value_ptr()));
            other.reset();
        }
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T>::optional(const optional<U>& other)
    {
        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(*other);
        }
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T>::optional(optional<U>&& other)
    {
        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(tempest::move(*other));
            other.reset();
        }
    }

    template <typename T>
    template <typename U>
        requires(detail::allow_direct_conversion<T, U>::value)
    inline constexpr optional<T>::optional(U&& value)
    {
        [[maybe_unused]] auto& constructed = _storage.construct(tempest::forward<U>(value));
    }

    template <typename T>
    inline optional<T>& optional<T>::operator=(nullopt_t) noexcept(is_nothrow_destructible_v<T>)
    {
        _storage.reset();
        return *this;
    }

    template <typename T>
    inline constexpr optional<T>& optional<T>::operator=(const optional& other)
        requires(!has_optional_sentinel<T>)
    {
        if (this == &other)
        {
            return *this;
        }

        _storage.reset();

        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(*other._storage.value_ptr());
        }

        return *this;
    }

    template <typename T>
    inline constexpr optional<T>& optional<T>::operator=(optional&& other) noexcept(
        is_nothrow_move_assignable_v<T> && is_nothrow_move_constructible_v<T> && is_nothrow_destructible_v<T>)
        requires(!has_optional_sentinel<T>)
    {
        if (this == &other)
        {
            return *this;
        }

        _storage.reset();

        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(tempest::move(*other._storage.value_ptr()));
            other.reset();
        }

        return *this;
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T>& optional<T>::operator=(const optional<U>& other)
    {
        _storage.reset();

        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(*other);
        }

        return *this;
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T>& optional<T>::operator=(optional<U>&& other)
    {
        _storage.reset();

        if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(tempest::move(*other));
            other.reset();
        }

        return *this;
    }

    template <typename T>
    template <typename U>
        requires(is_constructible_v<T, U>)
    inline constexpr optional<T>& optional<T>::operator=(U&& value)
    {
        _storage.reset();
        [[maybe_unused]] auto& constructed = _storage.construct(tempest::forward<U>(value));
        return *this;
    }

    template <typename T>
    inline constexpr typename optional<T>::iterator optional<T>::begin() noexcept
    {
        return has_value() ? _storage.value_ptr() : nullptr;
    }

    template <typename T>
    inline constexpr typename optional<T>::const_iterator optional<T>::begin() const noexcept
    {
        return has_value() ? _storage.value_ptr() : nullptr;
    }

    template <typename T>
    inline constexpr typename optional<T>::const_iterator optional<T>::cbegin() const noexcept
    {
        return begin();
    }

    template <typename T>
    inline constexpr typename optional<T>::iterator optional<T>::end() noexcept
    {
        return has_value() ? begin() + 1 : nullptr;
    }

    template <typename T>
    inline constexpr typename optional<T>::const_iterator optional<T>::end() const noexcept
    {
        return has_value() ? begin() + 1 : nullptr;
    }

    template <typename T>
    inline constexpr typename optional<T>::const_iterator optional<T>::cend() const noexcept
    {
        return end();
    }

    template <typename T>
    inline constexpr T& optional<T>::value() &
    {
        return *_storage.value_ptr();
    }

    template <typename T>
    inline constexpr const T& optional<T>::value() const&
    {
        return *_storage.value_ptr();
    }

    template <typename T>
    inline constexpr T&& optional<T>::value() &&
    {
        return tempest::move(*_storage.value_ptr());
    }

    template <typename T>
    inline constexpr const T&& optional<T>::value() const&&
    {
        return tempest::move(*_storage.value_ptr());
    }

    template <typename T>
    template <typename U>
    inline constexpr T optional<T>::value_or(U&& default_value) const&
    {
        return has_value() ? *_storage.value_ptr() : static_cast<T>(forward<U>(default_value));
    }

    template <typename T>
    template <typename U>
    inline constexpr T optional<T>::value_or(U&& default_value) &&
    {
        return has_value() ? tempest::move(*_storage.value_ptr()) : static_cast<T>(forward<U>(default_value));
    }

    template <typename T>
    inline constexpr T* optional<T>::operator->() noexcept
    {
        return _storage.value_ptr();
    }

    template <typename T>
    inline constexpr const T* optional<T>::operator->() const noexcept
    {
        return _storage.value_ptr();
    }

    template <typename T>
    inline constexpr T& optional<T>::operator*() & noexcept
    {
        return *_storage.value_ptr();
    }

    template <typename T>
    inline constexpr const T& optional<T>::operator*() const& noexcept
    {
        return *_storage.value_ptr();
    }

    template <typename T>
    inline constexpr T&& optional<T>::operator*() && noexcept
    {
        return tempest::move(*_storage.value_ptr());
    }

    template <typename T>
    inline constexpr const T&& optional<T>::operator*() const&& noexcept
    {
        return tempest::move(*_storage.value_ptr());
    }

    template <typename T>
    inline constexpr optional<T>::operator bool() const noexcept
    {
        return has_value();
    }

    template <typename T>
    inline constexpr bool optional<T>::has_value() const noexcept
    {
        return _storage.has_value();
    }

    template <typename T>
    inline constexpr void optional<T>::reset() noexcept(is_nothrow_destructible_v<T>)
    {
        _storage.reset();
    }

    template <typename T>
    inline constexpr void optional<T>::swap(optional& other) noexcept(is_nothrow_swappable_v<T>)
    {
        if (has_value() && other.has_value())
        {
            tempest::swap(*_storage.value_ptr(), *other._storage.value_ptr());
        }
        else if (has_value())
        {
            [[maybe_unused]] auto& constructed = other._storage.construct(tempest::move(*_storage.value_ptr()));
            _storage.reset();
        }
        else if (other.has_value())
        {
            [[maybe_unused]] auto& constructed = _storage.construct(tempest::move(*other._storage.value_ptr()));
            other._storage.reset();
        }
    }

    template <typename T>
    template <typename... Ts>
    inline constexpr T& optional<T>::emplace(Ts&&... args) noexcept(is_nothrow_constructible_v<T, Ts...> &&
                                                                    is_nothrow_destructible_v<T>)
    {
        _storage.reset();
        return _storage.construct(tempest::forward<Ts>(args)...);
    }

    template <typename T>
    template <typename Fn>
        requires invocable<Fn, T&> && is_optional<invoke_result_t<Fn, T&>>::value
    inline constexpr auto optional<T>::and_then(Fn&& fn) &
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), **this);
        }
        else
        {
            return remove_cvref_t<invoke_result_t<Fn, T&>>{};
        }
    }

    template <typename T>
    template <typename Fn>
        requires invocable<Fn, const T&> && is_optional<invoke_result_t<Fn, const T&>>::value
    inline constexpr auto optional<T>::and_then(Fn&& fn) const&
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), **this);
        }
        else
        {
            return remove_cvref_t<invoke_result_t<Fn, const T&>>{};
        }
    }

    template <typename T>
    template <typename Fn>
        requires invocable<Fn, T&&> && is_optional<invoke_result_t<Fn, T&&>>::value
    inline constexpr auto optional<T>::and_then(Fn&& fn) &&
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), tempest::move(**this));
        }
        else
        {
            return remove_cvref_t<invoke_result_t<Fn, T&&>>{};
        }
    }

    template <typename T>
    template <typename Fn>
        requires invocable<Fn, const T&&> && is_optional<invoke_result_t<Fn, const T&&>>::value
    inline constexpr auto optional<T>::and_then(Fn&& fn) const&&
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), tempest::move(**this));
        }
        else
        {
            return remove_cvref_t<invoke_result_t<Fn, const T&&>>{};
        }
    }

    template <typename T>
    template <typename Fn>
        requires(is_invocable<Fn, T&>::value && !is_void_v<invoke_result_t<Fn, T&>> &&
                 !is_reference_v<invoke_result_t<Fn, T&>>)
    inline constexpr auto optional<T>::transform(Fn&& fn) & -> optional<invoke_result_t<Fn, T&>>
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), **this);
        }
        else
        {
            return nullopt;
        }
    }

    template <typename T>
    template <typename Fn>
        requires(is_invocable<Fn, const T&>::value && !is_void_v<invoke_result_t<Fn, const T&>> &&
                 !is_reference_v<invoke_result_t<Fn, const T&>>)
    inline constexpr auto optional<T>::transform(Fn&& fn) const& -> optional<invoke_result_t<Fn, const T&>>
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), **this);
        }
        else
        {
            return nullopt;
        }
    }

    template <typename T>
    template <typename Fn>
        requires(is_invocable<Fn, T &&>::value && !is_void_v<invoke_result_t<Fn, T &&>> &&
                 !is_reference_v<invoke_result_t<Fn, T &&>>)
    inline constexpr auto optional<T>::transform(Fn&& fn) && -> optional<invoke_result_t<Fn, T&&>>
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), tempest::move(**this));
        }
        else
        {
            return nullopt;
        }
    }

    template <typename T>
    template <typename Fn>
        requires(is_invocable<Fn, const T &&>::value && !is_void_v<invoke_result_t<Fn, const T &&>> &&
                 !is_reference_v<invoke_result_t<Fn, const T &&>>)
    inline constexpr auto optional<T>::transform(Fn&& fn) const&& -> optional<invoke_result_t<Fn, const T&&>>
    {
        if (*this)
        {
            return tempest::invoke(tempest::forward<Fn>(fn), tempest::move(**this));
        }
        else
        {
            return nullopt;
        }
    }

    template <typename T>
    template <typename Fn>
        requires invocable<Fn> && is_same_v<remove_cvref_t<invoke_result_t<Fn>>, optional<T>>
    inline constexpr optional<T> optional<T>::or_else(Fn&& f) const&
    {
        if (*this)
        {
            return *this;
        }

        return tempest::invoke(tempest::forward<Fn>(f));
    }

    template <typename T>
    template <typename Fn>
        requires invocable<Fn> && is_same_v<remove_cvref_t<invoke_result_t<Fn>>, optional<T>>
    inline constexpr optional<T> optional<T>::or_else(Fn&& f) &&
    {
        if (*this)
        {
            return tempest::move(*this);
        }

        return tempest::invoke(tempest::forward<Fn>(f));
    }

    template <typename T>
    inline constexpr optional<T&>::optional(nullopt_t) noexcept : _ref{nullptr}
    {
    }

    template <typename T>
    inline constexpr optional<T&>::optional(const optional& other) : _ref{other._ref}
    {
    }

    template <typename T>
    inline constexpr optional<T&>::optional(optional&& other) noexcept : _ref{tempest::exchange(other._ref, nullptr)}
    {
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T&>::optional(const optional<U>& other) : _ref{&*other}
    {
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T&>::optional(optional<U>&& other)
    {
        _ref = &*other;
        other.reset();
    }

    template <typename T>
    template <typename U>
        requires(is_constructible_v<T, U>)
    inline constexpr optional<T&>::optional(U&& value)
    {
        _ref = &value;
    }

    template <typename T>
    inline constexpr optional<T&>& optional<T&>::operator=(nullopt_t) noexcept
    {
        _ref = nullptr;

        return *this;
    }

    template <typename T>
    inline constexpr optional<T&>& optional<T&>::operator=(const optional& other)
    {
        _ref = other._ref;
        return *this;
    }

    template <typename T>
    inline constexpr optional<T&>& optional<T&>::operator=(optional&& other) noexcept
    {
        if (this == &other)
        {
            return *this;
        }

        _ref = tempest::exchange(other._ref, nullptr);
        return *this;
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T&>& optional<T&>::operator=(const optional<U>& other)
    {
        _ref = &*other._ref;

        return *this;
    }

    template <typename T>
    template <typename U>
        requires(is_convertible_v<U, T>)
    inline constexpr optional<T&>& optional<T&>::operator=(optional<U>&& other)
    {
        if (this != &other)
        {
            _ref = &*other._ref;
            other.reset();
        }

        return *this;
    }

    template <typename T>
    template <typename U>
        requires(is_constructible_v<T, U>)
    inline constexpr optional<T&>& optional<T&>::operator=(U&& value)
    {
        _ref = &value;

        return *this;
    }

    template <typename T>
    inline constexpr typename optional<T&>::iterator optional<T&>::begin() noexcept
    {
        return _ref;
    }

    template <typename T>
    inline constexpr typename optional<T&>::const_iterator optional<T&>::begin() const noexcept
    {
        return _ref;
    }

    template <typename T>
    inline constexpr typename optional<T&>::const_iterator optional<T&>::cbegin() const noexcept
    {
        return _ref;
    }

    template <typename T>
    inline constexpr typename optional<T&>::iterator optional<T&>::end() noexcept
    {
        return has_value() ? begin() + 1 : nullptr;
    }

    template <typename T>
    inline constexpr typename optional<T&>::const_iterator optional<T&>::end() const noexcept
    {
        return has_value() ? begin() + 1 : nullptr;
    }

    template <typename T>
    inline constexpr typename optional<T&>::const_iterator optional<T&>::cend() const noexcept
    {
        return end();
    }

    template <typename T>
    inline constexpr T& optional<T&>::value() &
    {
        return *_ref;
    }

    template <typename T>
    inline constexpr const T& optional<T&>::value() const&
    {
        return *_ref;
    }

    template <typename T>
    inline constexpr T&& optional<T&>::value() &&
    {
        return tempest::move(*_ref);
    }

    template <typename T>
    inline constexpr const T&& optional<T&>::value() const&&
    {
        return tempest::move(*_ref);
    }

    template <typename T>
    template <typename U>
    inline constexpr T optional<T&>::value_or(U&& default_value) const&
    {
        return has_value() ? *_ref : static_cast<T>(forward<U>(default_value));
    }

    template <typename T>
    template <typename U>
    inline constexpr T optional<T&>::value_or(U&& default_value) &&
    {
        return has_value() ? tempest::move(*_ref) : static_cast<T>(forward<U>(default_value));
    }

    template <typename T>
    inline constexpr T* optional<T&>::operator->() noexcept
    {
        return _ref;
    }

    template <typename T>
    inline constexpr const T* optional<T&>::operator->() const noexcept
    {
        return _ref;
    }

    template <typename T>
    inline constexpr T& optional<T&>::operator*() & noexcept
    {
        return *_ref;
    }

    template <typename T>
    inline constexpr const T& optional<T&>::operator*() const& noexcept
    {
        return *_ref;
    }

    template <typename T>
    inline constexpr T&& optional<T&>::operator*() && noexcept
    {
        return tempest::move(*_ref);
    }

    template <typename T>
    inline constexpr const T&& optional<T&>::operator*() const&& noexcept
    {
        return tempest::move(*_ref);
    }

    template <typename T>
    inline constexpr optional<T&>::operator bool() const noexcept
    {
        return has_value();
    }

    template <typename T>
    inline constexpr bool optional<T&>::has_value() const noexcept
    {
        return _ref != nullptr;
    }

    template <typename T>
    inline constexpr void optional<T&>::reset() noexcept
    {
        _ref = nullptr;
    }

    template <typename T>
    inline constexpr void optional<T&>::swap(optional& other) noexcept
    {
        tempest::swap(_ref, other._ref);
    }

    template <typename T>
    inline constexpr void swap(optional<T>& lhs, optional<T>& rhs) noexcept(noexcept(lhs.swap(rhs)))
    {
        lhs.swap(rhs);
    }

    template <typename T>
    inline constexpr bool operator==(const optional<T>& lhs, const optional<T>& rhs)
    {
        return lhs.has_value() == rhs.has_value() && (!lhs.has_value() || *lhs == *rhs);
    }

    template <typename T>
    inline constexpr bool operator!=(const optional<T>& lhs, const optional<T>& rhs)
    {
        return !(lhs == rhs);
    }
} // namespace tempest

#endif // tempest_core_optional_hpp