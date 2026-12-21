#include <tempest/int.hpp>
#include <tempest/optional.hpp>
#include <tempest/type_traits.hpp>
#include <tempest/string_view.hpp>
#include <tempest/utility.hpp>

#include <gtest/gtest.h>

TEST(optional, default_construct)
{
    tempest::optional<int> opt;
    EXPECT_FALSE(opt.has_value());
}

TEST(optional, value_construct)
{
    tempest::optional<int> opt(42);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 42);
}

TEST(optional, copy_construct)
{
    tempest::optional<int> opt(42);
    const tempest::optional<int>& opt2(opt);
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), 42);
}

TEST(optional, copy_construct_empty)
{
    tempest::optional<int> opt;
    const tempest::optional<int>& opt2(opt);
    EXPECT_FALSE(opt2.has_value());
}

TEST(optional, move_construct)
{
    tempest::optional<int> opt(42);
    tempest::optional<int> opt2(tempest::move(opt));
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), 42);
}

TEST(optional, move_construct_empty)
{
    tempest::optional<int> opt;
    tempest::optional<int> opt2(tempest::move(opt));
    EXPECT_FALSE(opt2.has_value());
}

TEST(optional, copy_assign)
{
    tempest::optional<int> opt(42);
    tempest::optional<int> opt2;
    opt2 = opt;
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), 42);
}

TEST(optional, copy_assign_empty)
{
    tempest::optional<int> opt;
    tempest::optional<int> opt2(42);
    opt2 = opt;
    EXPECT_FALSE(opt2.has_value());
}

TEST(optional, copy_assign_from_empty)
{
    tempest::optional<int> opt(42);
    tempest::optional<int> opt2;
    opt2 = opt;
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), 42);
}

TEST(optional, move_assign)
{
    tempest::optional<int> opt(42);
    tempest::optional<int> opt2;
    opt2 = tempest::move(opt);
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), 42);
}

TEST(optional, move_assign_empty)
{
    tempest::optional<int> opt;
    tempest::optional<int> opt2(42);
    opt2 = tempest::move(opt);
    EXPECT_FALSE(opt2.has_value());
}

TEST(optional, copy_assign_value)
{
    tempest::optional<int> opt(42);
    opt = 43;
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 43);
}

TEST(optional, copy_assign_empty_value)
{
    tempest::optional<int> opt;
    opt = 42;
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 42);
}

TEST(optional, assign_nullopt)
{
    tempest::optional<int> opt(42);
    opt = tempest::nullopt;
    EXPECT_FALSE(opt.has_value());
}

TEST(optional, move_assign_value)
{
    tempest::optional<int> opt(42);
    opt = 43;
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 43);
}

TEST(optional, move_assign_empty_value)
{
    tempest::optional<int> opt;
    opt = 42;
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 42);
}

TEST(optional, make_optional)
{
    auto opt = tempest::make_optional(42);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 42);
}

TEST(optional, none)
{
    tempest::optional<int> opt = tempest::none();
    EXPECT_FALSE(opt.has_value());
}

TEST(optional, some)
{
    tempest::optional<int> opt = tempest::some(42);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 42);
}

TEST(optional, emplace)
{
    tempest::optional<int> opt;
    opt.emplace(42);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 42);
}

TEST(optional, emplace_with_value)
{
    tempest::optional<int> opt(42);
    opt.emplace(43);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 43);
}

TEST(optional, swap)
{
    tempest::optional<int> opt(42);
    tempest::optional<int> opt2(43);
    opt.swap(opt2);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 43);
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), 42);
}

TEST(optional, swap_lhs_empty)
{
    tempest::optional<int> opt;
    tempest::optional<int> opt2(42);
    opt.swap(opt2);
    EXPECT_TRUE(opt.has_value());
    EXPECT_EQ(opt.value(), 42);
    EXPECT_FALSE(opt2.has_value());
}

TEST(optional, swap_rhs_empty)
{
    tempest::optional<int> opt(42);
    tempest::optional<int> opt2;
    opt.swap(opt2);
    EXPECT_FALSE(opt.has_value());
    EXPECT_TRUE(opt2.has_value());
    EXPECT_EQ(opt2.value(), 42);
}

TEST(optional, swap_both_empty)
{
    tempest::optional<int> opt;
    tempest::optional<int> opt2;
    opt.swap(opt2);
    EXPECT_FALSE(opt.has_value());
    EXPECT_FALSE(opt2.has_value());
}

TEST(optional, value_or)
{
    tempest::optional<int> opt(42);
    EXPECT_EQ(opt.value_or(43), 42);
}

TEST(optional, value_or_empty)
{
    tempest::optional<int> opt;
    EXPECT_EQ(opt.value_or(43), 43);
}

TEST(optional, construct_non_trivial)
{
    tempest::string_view sv = "Hello, World!";
    tempest::optional<tempest::string_view> sv_opt = sv;
    
}


namespace
{
    struct sentinel_handle
    {
        static constexpr tempest::uint32_t invalid_id = ~0U;

        tempest::uint32_t id = invalid_id;

        [[nodiscard]] friend constexpr auto operator==(const sentinel_handle& lhs, const sentinel_handle& rhs) noexcept
            -> bool = default;
    };

    struct sentinel_handle_wrapper
    {
        tempest::uint32_t raw_id = 0U;

        [[nodiscard]] constexpr operator sentinel_handle() const noexcept
        {
            return sentinel_handle{.id = raw_id};
        }
    };
} // namespace

template <>
struct tempest::optional_traits<sentinel_handle>
{
    static constexpr bool has_sentinel = true;

    [[nodiscard]] static constexpr auto invalid_value() noexcept -> sentinel_handle
    {
        return sentinel_handle{.id = sentinel_handle::invalid_id};
    }

    [[nodiscard]] static constexpr auto is_valid(const sentinel_handle& handle) noexcept -> bool
    {
        return handle.id != sentinel_handle::invalid_id;
    }
};

// =================================================================================================
// Sentinel-Optimized Optional Tests
// =================================================================================================

static_assert(sizeof(tempest::optional<sentinel_handle>) == sizeof(sentinel_handle));
static_assert(tempest::is_trivially_copyable_v<tempest::optional<sentinel_handle>>);
static_assert(sizeof(tempest::optional<tempest::uint32_t>) > sizeof(tempest::uint32_t));

/// @brief Verifies default and nullopt construction leave a sentinel optional empty.
TEST(optional_sentinel, default_and_nullopt_construct)
{
    // Setup & Act
    const auto default_opt = tempest::optional<sentinel_handle>();
    const auto nullopt_opt = tempest::optional<sentinel_handle>(tempest::nullopt);

    // Assert
    EXPECT_FALSE(default_opt.has_value());
    EXPECT_FALSE(static_cast<bool>(default_opt));
    EXPECT_FALSE(nullopt_opt.has_value());
    EXPECT_FALSE(static_cast<bool>(nullopt_opt));
}

/// @brief Verifies value construction, dereference, member access, value(), and value_or().
TEST(optional_sentinel, value_accessors)
{
    // Setup
    const auto expected_handle = sentinel_handle{.id = 7U};
    const auto fallback_handle = sentinel_handle{.id = 99U};

    // Act
    auto engaged_opt = tempest::optional<sentinel_handle>(expected_handle);
    const auto empty_opt = tempest::optional<sentinel_handle>();

    // Assert
    EXPECT_TRUE(engaged_opt.has_value());
    EXPECT_TRUE(static_cast<bool>(engaged_opt));
    EXPECT_EQ(*engaged_opt, expected_handle);
    EXPECT_EQ(engaged_opt->id, 7U);
    EXPECT_EQ(engaged_opt.value(), expected_handle);
    EXPECT_EQ(engaged_opt.value_or(fallback_handle), expected_handle);
    EXPECT_EQ(empty_opt.value_or(fallback_handle), fallback_handle);
}

/// @brief Verifies copy and move construction and assignment for sentinel optionals.
TEST(optional_sentinel, copy_and_move_semantics)
{
    // Setup
    const auto original = tempest::optional<sentinel_handle>(sentinel_handle{.id = 12U});
    const auto empty = tempest::optional<sentinel_handle>();

    // Act
    const auto copy_constructed = original;
    auto copy_assigned = tempest::optional<sentinel_handle>();
    copy_assigned = original;
    auto move_source = original;
    const auto move_constructed = tempest::move(move_source);
    auto move_assigned = tempest::optional<sentinel_handle>();
    move_assigned = tempest::optional<sentinel_handle>(sentinel_handle{.id = 34U});
    auto cleared = original;
    cleared = empty;

    // Assert
    EXPECT_TRUE(copy_constructed.has_value());
    EXPECT_EQ(copy_constructed.value().id, 12U);
    EXPECT_TRUE(copy_assigned.has_value());
    EXPECT_EQ(copy_assigned.value().id, 12U);
    EXPECT_TRUE(move_constructed.has_value());
    EXPECT_EQ(move_constructed.value().id, 12U);
    EXPECT_TRUE(move_assigned.has_value());
    EXPECT_EQ(move_assigned.value().id, 34U);
    EXPECT_FALSE(cleared.has_value());
}

/// @brief Verifies nullopt assignment, reset(), emplace(), and swap() on sentinel optionals.
TEST(optional_sentinel, reset_emplace_and_swap)
{
    // Setup
    auto first = tempest::optional<sentinel_handle>(sentinel_handle{.id = 1U});
    auto second = tempest::optional<sentinel_handle>();

    // Act & Assert
    first.swap(second);
    EXPECT_FALSE(first.has_value());
    EXPECT_TRUE(second.has_value());
    EXPECT_EQ(second->id, 1U);

    const auto& emplaced = first.emplace(sentinel_handle{.id = 55U});
    EXPECT_TRUE(first.has_value());
    EXPECT_EQ(emplaced.id, 55U);

    first = tempest::nullopt;
    EXPECT_FALSE(first.has_value());

    second.reset();
    EXPECT_FALSE(second.has_value());
}

/// @brief Verifies equality, inequality, and iterator range behavior for sentinel optionals.
TEST(optional_sentinel, equality_and_iterators)
{
    // Setup
    auto engaged_a = tempest::optional<sentinel_handle>(sentinel_handle{.id = 4U});
    auto engaged_b = tempest::optional<sentinel_handle>(sentinel_handle{.id = 4U});
    auto engaged_c = tempest::optional<sentinel_handle>(sentinel_handle{.id = 9U});
    auto empty_a = tempest::optional<sentinel_handle>();
    auto empty_b = tempest::optional<sentinel_handle>();

    // Assert
    EXPECT_TRUE(engaged_a == engaged_b);
    EXPECT_FALSE(engaged_a != engaged_b);
    EXPECT_TRUE(engaged_a != engaged_c);
    EXPECT_TRUE(empty_a == empty_b);
    EXPECT_TRUE(engaged_a != empty_a);
    EXPECT_EQ(engaged_a.begin() + 1, engaged_a.end());
    EXPECT_EQ(engaged_a.cbegin() + 1, engaged_a.cend());
    EXPECT_EQ(empty_a.begin(), empty_a.end());
    EXPECT_EQ(empty_a.cbegin(), empty_a.cend());
}

/// @brief Verifies converting construction and assignment from another optional type.
TEST(optional_sentinel, converting_optional_ops)
{
    // Setup
    const auto wrapped = tempest::optional<sentinel_handle_wrapper>(sentinel_handle_wrapper{.raw_id = 21U});
    const auto empty_wrapped = tempest::optional<sentinel_handle_wrapper>();

    // Act
    const auto converted_ctor = tempest::optional<sentinel_handle>(wrapped);
    auto converted_assign = tempest::optional<sentinel_handle>();
    converted_assign = wrapped;
    auto converted_empty = converted_assign;
    converted_empty = empty_wrapped;

    // Assert
    EXPECT_TRUE(converted_ctor.has_value());
    EXPECT_EQ(converted_ctor->id, 21U);
    EXPECT_TRUE(converted_assign.has_value());
    EXPECT_EQ(converted_assign->id, 21U);
    EXPECT_FALSE(converted_empty.has_value());
}

/// @brief Verifies monadic and_then(), transform(), and or_else() on sentinel optionals.
TEST(optional_sentinel, monadic_operations)
{
    // Setup
    const auto engaged = tempest::optional<sentinel_handle>(sentinel_handle{.id = 10U});
    const auto empty = tempest::optional<sentinel_handle>();

    // Act
    const auto chained_ok =
        engaged.and_then([](const sentinel_handle& handle) -> tempest::optional<tempest::uint32_t> {
            return handle.id * 2U;
        });
    const auto chained_empty =
        empty.and_then([](const sentinel_handle& handle) -> tempest::optional<tempest::uint32_t> {
            return handle.id * 2U;
        });
    const auto transformed_ok = engaged.transform([](const sentinel_handle& handle) { return handle.id + 5U; });
    const auto transformed_empty = empty.transform([](const sentinel_handle& handle) { return handle.id + 5U; });
    const auto fallback_ok =
        engaged.or_else([]() { return tempest::optional<sentinel_handle>(sentinel_handle{.id = 88U}); });
    const auto fallback_empty =
        empty.or_else([]() { return tempest::optional<sentinel_handle>(sentinel_handle{.id = 88U}); });

    // Assert
    EXPECT_TRUE(chained_ok.has_value());
    EXPECT_EQ(*chained_ok, 20U);
    EXPECT_FALSE(chained_empty.has_value());
    EXPECT_TRUE(transformed_ok.has_value());
    EXPECT_EQ(*transformed_ok, 15U);
    EXPECT_FALSE(transformed_empty.has_value());
    EXPECT_TRUE(fallback_ok.has_value());
    EXPECT_EQ(fallback_ok->id, 10U);
    EXPECT_TRUE(fallback_empty.has_value());
    EXPECT_EQ(fallback_empty->id, 88U);
}
