#include <gtest/gtest.h>

#include <tempest/expected.hpp>

TEST(expected, default_constructor)
{
    tempest::expected<int, int> e;

    EXPECT_TRUE(e.has_value());
}

TEST(expected, copy_constructor)
{
    tempest::expected<int, int> e(tempest::unexpect);
    const tempest::expected<int, int>& e2(e);

    EXPECT_FALSE(e2.has_value());
}

TEST(expected, move_constructor)
{
    tempest::expected<int, int> e(tempest::unexpect);
    tempest::expected<int, int> e2(tempest::move(e));

    EXPECT_FALSE(e2.has_value());
}

TEST(expected, value_construction)
{
    tempest::expected<int, int> e(42);

    EXPECT_TRUE(e.has_value());
    EXPECT_EQ(*e, 42);
}

TEST(expected, error_construction)
{
    tempest::expected<int, int> e(tempest::unexpected(42));

    EXPECT_FALSE(e.has_value());
    EXPECT_EQ(e.error(), 42);
}

TEST(expected, copy_assignment)
{
    tempest::expected<int, int> e(tempest::unexpect);
    const tempest::expected<int, int>& e2 = e;

    EXPECT_FALSE(e2.has_value());
}

TEST(expected, move_assignment)
{
    tempest::expected<int, int> e(tempest::unexpect);
    tempest::expected<int, int> e2 = tempest::move(e);

    EXPECT_FALSE(e2.has_value());
}

TEST(expected, result_value_assignment)
{
    tempest::expected<int, int> e(tempest::unexpect);

    e = 42;

    EXPECT_TRUE(e.has_value());
    EXPECT_EQ(*e, 42);
}

TEST(expected, result_error_assignment)
{
    tempest::expected<int, int> e(tempest::unexpect);

    e = tempest::unexpected(42);

    EXPECT_FALSE(e.has_value());
    EXPECT_EQ(e.error(), 42);
}

TEST(expected, value_or_with_value)
{
    tempest::expected<int, int> e(42);

    EXPECT_EQ(e.value_or(0), 42);
}

TEST(expected, value_or_with_error)
{
    tempest::expected<int, int> e(tempest::unexpected(42));

    EXPECT_EQ(e.value_or(0), 0);
}

TEST(expected, error_or_with_value)
{
    tempest::expected<int, int> e(42);

    EXPECT_EQ(e.error_or(0), 0);
}

TEST(expected, error_or_with_error)
{
    tempest::expected<int, int> e(tempest::unexpected(42));

    EXPECT_EQ(e.error_or(0), 42);
}

TEST(expected, and_then_with_value)
{
    tempest::expected<int, int> e(10);
    auto e2 = e.and_then([](int value) -> tempest::expected<int, int> { return tempest::expected<int, int>(value * 2); });
    EXPECT_TRUE(e2.has_value());
    EXPECT_EQ(*e2, 20);
}

TEST(expected, and_then_with_value_return_error)
{
    tempest::expected<int, int> e(10);
    auto e2 = e.and_then([](int) -> tempest::expected<int, int> { return tempest::expected<int, int>(tempest::unexpected(42)); });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected, and_then_with_error)
{
    tempest::expected<int, int> e(tempest::unexpected(42));
    auto e2 = e.and_then([](int value) -> tempest::expected<int, int> { return tempest::expected<int, int>(value * 2); });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected, transform_with_value)
{
    tempest::expected<int, int> e(10);
    auto e2 = e.transform([](int value) -> int { return value * 2; });
    EXPECT_TRUE(e2.has_value());
    EXPECT_EQ(*e2, 20);
}

TEST(expected, transform_with_error)
{
    tempest::expected<int, int> e(tempest::unexpected(42));
    auto e2 = e.transform([](int value) -> int { return value * 2; });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected, or_else_with_value)
{
    tempest::expected<int, int> e(10);
    auto e2 = e.or_else([](int) -> tempest::expected<int, int> { return tempest::expected<int, int>(42); });
    EXPECT_TRUE(e2.has_value());
    EXPECT_EQ(*e2, 10);
}

TEST(expected, or_else_with_error)
{
    tempest::expected<int, int> e(tempest::unexpected(42));
    auto e2 = e.or_else([](int) -> tempest::expected<int, int> { return tempest::expected<int, int>(84); });
    EXPECT_TRUE(e2.has_value());
    EXPECT_EQ(*e2, 84);
}

TEST(expected, or_else_with_error_return_error)
{
    tempest::expected<int, int> e(tempest::unexpected(42));
    auto e2 = e.or_else([](int err) -> tempest::expected<int, int> { return tempest::expected<int, int>(tempest::unexpected(err + 1)); });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 43);
}

TEST(expected, transform_error_with_value)
{
    tempest::expected<int, int> e(10);
    auto e2 = e.transform_error([](int err) -> int { return err + 1; });
    EXPECT_TRUE(e2.has_value());
    EXPECT_EQ(*e2, 10);
}

TEST(expected, transform_error_with_error)
{
    tempest::expected<int, int> e(tempest::unexpected(42));
    auto e2 = e.transform_error([](int err) -> int { return err + 1; });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 43);
}

TEST(expected, equality_same_value)
{
    tempest::expected<int, int> e1(42);
    tempest::expected<int, int> e2(42);
    EXPECT_TRUE(e1 == e2);
    EXPECT_TRUE(e2 == e1);
}

TEST(expected, equality_same_error)
{
    tempest::expected<int, int> e1(tempest::unexpected(42));
    tempest::expected<int, int> e2(tempest::unexpected(42));
    EXPECT_TRUE(e1 == e2);
    EXPECT_TRUE(e2 == e1);
}

TEST(expected, equality_value_error)
{
    tempest::expected<int, int> e1(42);
    tempest::expected<int, int> e2(tempest::unexpected(42));
    EXPECT_FALSE(e1 == e2);
    EXPECT_FALSE(e2 == e1);
}

TEST(expected, equality_different_value)
{
    tempest::expected<int, int> e1(42);
    tempest::expected<int, int> e2(84);
    EXPECT_FALSE(e1 == e2);
    EXPECT_FALSE(e2 == e1);
}

TEST(expected, equality_different_error)
{
    tempest::expected<int, int> e1(tempest::unexpected(42));
    tempest::expected<int, int> e2(tempest::unexpected(84));
    EXPECT_FALSE(e1 == e2);
    EXPECT_FALSE(e2 == e1);
}

TEST(expected_void, default_constructor)
{
    tempest::expected<void, int> e;
    EXPECT_TRUE(e.has_value());
}

TEST(expected_void, error_construction)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    EXPECT_FALSE(e.has_value());
    EXPECT_EQ(e.error(), 42);
}

TEST(expected_void, copy_constructor)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    const tempest::expected<void, int>& e2(e);
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected_void, move_constructor)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    tempest::expected<void, int> e2(tempest::move(e));
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected_void, error_assignment)
{
    tempest::expected<void, int> e;
    e = tempest::unexpected(42);
    EXPECT_FALSE(e.has_value());
    EXPECT_EQ(e.error(), 42);
}

TEST(expected_void, error_or_with_value)
{
    tempest::expected<void, int> e;
    EXPECT_EQ(e.error_or(0), 0);
}

TEST(expected_void, error_or_with_error)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    EXPECT_EQ(e.error_or(0), 42);
}

TEST(expected_void, and_then_with_value)
{
    tempest::expected<void, int> e;
    auto e2 = e.and_then([]() -> tempest::expected<int, int> { return tempest::expected<int, int>(42); });
    EXPECT_TRUE(e2.has_value());
    EXPECT_EQ(*e2, 42);
}

TEST(expected_void, and_then_with_value_return_unexpected)
{
    tempest::expected<void, int> e;
    auto e2 = e.and_then([]() -> tempest::expected<int, int> { return tempest::expected<int, int>(tempest::unexpected(42)); });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected_void, and_then_with_error)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    auto e2 = e.and_then([]() -> tempest::expected<int, int> { return tempest::expected<int, int>(42); });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected_void, transform_with_value)
{
    tempest::expected<void, int> e;
    auto e2 = e.transform([]() -> int { return 42; });
    EXPECT_TRUE(e2.has_value());
    EXPECT_EQ(*e2, 42);
}

TEST(expected_void, transform_with_error)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    auto e2 = e.transform([]() -> int { return 42; });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 42);
}

TEST(expected_void, or_else_with_value)
{
    tempest::expected<void, int> e;
    auto e2 = e.or_else([](int) -> tempest::expected<void, int> { return {}; });
    EXPECT_TRUE(e2.has_value());
}

TEST(expected_void, or_else_with_error)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    auto e2 = e.or_else([](int) -> tempest::expected<void, int> { return tempest::expected<void, int>(tempest::unexpected(84)); });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 84);
}

TEST(expected_void, or_else_with_error_return_error)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    auto e2 = e.or_else([](int err) -> tempest::expected<void, int> { return tempest::expected<void, int>(tempest::unexpected(err + 1)); });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 43);
}

TEST(expected_void, transform_error_with_value)
{
    tempest::expected<void, int> e;
    auto e2 = e.transform_error([](int err) -> int { return err + 1; });
    EXPECT_TRUE(e2.has_value());
}

TEST(expected_void, transform_error_with_error)
{
    tempest::expected<void, int> e(tempest::unexpected(42));
    auto e2 = e.transform_error([](int err) -> int { return err + 1; });
    EXPECT_FALSE(e2.has_value());
    EXPECT_EQ(e2.error(), 43);
}

TEST(expected_void, expected_equal_void_both_value)
{
    tempest::expected<void, int> e1;
    tempest::expected<void, int> e2;
    EXPECT_TRUE(e1 == e2);
    EXPECT_TRUE(e2 == e1);
}

TEST(expected_void, expected_equal_void_both_error)
{
    tempest::expected<void, int> e1(tempest::unexpected(42));
    tempest::expected<void, int> e2(tempest::unexpected(42));
    EXPECT_TRUE(e1 == e2);
    EXPECT_TRUE(e2 == e1);
}

TEST(expected_void, expected_not_equal_void_value_error)
{
    tempest::expected<void, int> e1;
    tempest::expected<void, int> e2(tempest::unexpected(42));
    EXPECT_FALSE(e1 == e2);
    EXPECT_FALSE(e2 == e1);
}

TEST(expected_void, expected_not_equal_void_error_value)
{
    tempest::expected<void, int> e1(tempest::unexpected(42));
    tempest::expected<void, int> e2;
    EXPECT_FALSE(e1 == e2);
    EXPECT_FALSE(e2 == e1);
}

TEST(expected_void, expected_not_equal_void_both_different_error)
{
    tempest::expected<void, int> e1(tempest::unexpected(42));
    tempest::expected<void, int> e2(tempest::unexpected(84));
    EXPECT_FALSE(e1 == e2);
    EXPECT_FALSE(e2 == e1);
}

TEST(expected, visit_value_void_return)
{
    auto e = tempest::expected<char, int>{'c'};
    auto called = false;

    tempest::visit([&](auto c) -> auto {
        if constexpr (tempest::is_same_v<tempest::remove_cvref_t<decltype(c)>, char>)
        {
            called = true;
            EXPECT_EQ(c, 'c');
        }
    }, e);

    EXPECT_TRUE(called);
}

TEST(expected, visit_error_void_return)
{
    auto e = tempest::expected<char, int>{tempest::unexpected(42)};
    auto called = false;

    tempest::visit([&](auto err) -> auto {
        if constexpr (tempest::is_same_v<tempest::remove_cvref_t<decltype(err)>, int>)
        {
            called = true;
            EXPECT_EQ(err, 42);
        }
    }, e);

    EXPECT_TRUE(called);
}

TEST(expected, visit_value_with_return)
{
    auto e = tempest::expected<char, int>{'c'};

    const auto result = tempest::visit([&](auto c) -> auto {
        return static_cast<bool>(tempest::is_same_v<tempest::remove_cvref_t<decltype(c)>, char>);
    }, e);

    EXPECT_TRUE(result);
}

TEST(expected, visit_error_with_return)
{
    auto e = tempest::expected<char, int>{tempest::unexpected(42)};

    const auto result = tempest::visit([&](auto err) -> auto {
        if constexpr (tempest::is_same_v<tempest::remove_cvref_t<decltype(err)>, int>)
        {
            return err;
        }
        else
        {
            return -1;
        }
    }, e);

    EXPECT_EQ(result, 42);
}

TEST(expected, visit_value_with_return_callable_object)
{
    struct Callable
    {
        auto operator()(char c) const -> char
        {
            return c;
        }

        auto operator()(int /*unused*/) const -> char
        {
            return 'i';
        }
    };

    auto e = tempest::expected<char, int>{'d'};
    const auto result = tempest::visit(Callable{}, e);

    EXPECT_EQ(result, 'd');
}

TEST(expected, visit_error_with_return_callable_object)
{
    struct Callable
    {
        auto operator()(char /*unused*/) const -> int
        {
            return -1;
        }
        auto operator()(int err) const -> int
        {
            return err;
        }
    };

    auto e = tempest::expected<char, int>{tempest::unexpected(84)};
    const auto result = tempest::visit(Callable{}, e);
    EXPECT_EQ(result, 84);
}

TEST(expected_void, visit_value_void_return)
{
    auto e = tempest::expected<void, int>{};
    auto called = false;

    tempest::visit([&](auto...) -> auto { called = true; }, e);

    EXPECT_TRUE(called);
}

TEST(expected_void, visit_error_with_return_callable_object)
{
    struct Callable
    {
        auto operator()() const -> int
        {
            return -1;
        }

        auto operator()(int err) const -> int
        {
            return err;
        }
    };

    auto e = tempest::expected<void, int>{tempest::unexpected(168)};
    const auto result = tempest::visit(Callable{}, e);

    EXPECT_EQ(result, 168);
}

TEST(expected_void, visit_value_with_return_callable_object)
{
    struct Callable
    {
        auto operator()() const -> int
        {
            return 42;
        }

        auto operator()(int /*unused*/) const -> int
        {
            return -1;
        }
    };

    auto e = tempest::expected<void, int>{};
    const auto result = tempest::visit(Callable{}, e);
    
    EXPECT_EQ(result, 42);
}


// ============================================================================
// unwrap helper tests
// ============================================================================

/// @brief Verifies that unwrapping a const lvalue expected returns a const reference to the stored value.
TEST(expected, unwrap_const_lvalue_returns_reference)
{
    // Setup
    const auto result = tempest::expected<int, int>(42);

    // Act
    const auto& value = tempest::unwrap(result);

    // Assert
    EXPECT_EQ(value, 42);
    EXPECT_EQ(&value, &(*result));
}

/// @brief Verifies that unwrapping an rvalue expected moves out move-only values by value.
TEST(expected, unwrap_rvalue_moves_move_only_value)
{
    // Setup
    auto make_ptr = []() -> tempest::expected<tempest::unique_ptr<int>, int> {
        return tempest::make_unique<int>(99);
    };

    // Act
    const auto ptr = tempest::unwrap(make_ptr());

    // Assert
    ASSERT_NE(ptr.get(), nullptr);
    EXPECT_EQ(*ptr, 99);
}

/// @brief Verifies that unwrapping a successful expected<void, E> succeeds without error.
TEST(expected, unwrap_void_expected_succeeds)
{
    // Setup
    const auto result = tempest::expected<void, int>();

    // Act / Assert
    tempest::unwrap(result);
    EXPECT_TRUE(result.has_value());
}

/// @brief Verifies that unwrap works in constant evaluation contexts for both lvalue and rvalue overloads.
TEST(expected, unwrap_constexpr_evaluation)
{
    // Setup / Act
    constexpr auto lvalue_result = tempest::expected<int, int>(7);
    constexpr auto lvalue_value = tempest::unwrap(lvalue_result);
    constexpr auto rvalue_value = tempest::unwrap(tempest::expected<int, int>(13));

    // Assert
    static_assert(lvalue_value == 7);
    static_assert(rvalue_value == 13);
    EXPECT_EQ(lvalue_value, 7);
    EXPECT_EQ(rvalue_value, 13);
}


// ============================================================================
// expected<T&, E> specialization tests
// ============================================================================

/// @brief Verifies that expected<T&, E> binds to an lvalue, preserves identity, and supports mutation.
TEST(expected, reference_lvalue_identity_and_mutation)
{
    // Setup
    auto target = 10;
    auto result = tempest::expected<int&, int>(target);

    // Act
    *result = 25;

    // Assert
    EXPECT_TRUE(result.has_value());
    EXPECT_EQ(target, 25);
    EXPECT_EQ(&(*result), &target);
    EXPECT_EQ(result.operator->(), &target);
    EXPECT_EQ(&result.value(), &target);
}

/// @brief Verifies that expected<const T&, E> binds to mutable and const lvalues and preserves identity.
TEST(expected, const_reference_binding_and_unwrap)
{
    // Setup
    auto mutable_target = 42;
    const auto const_target = 77;
    const auto from_mutable = tempest::expected<const int&, int>(mutable_target);
    const auto from_const = tempest::expected<const int&, int>(const_target);

    // Act
    const auto& unwrapped_mutable = tempest::unwrap(from_mutable);
    const auto& unwrapped_const = tempest::unwrap(from_const);

    // Assert
    EXPECT_EQ(&unwrapped_mutable, &mutable_target);
    EXPECT_EQ(&unwrapped_const, &const_target);
    EXPECT_EQ(unwrapped_mutable, 42);
    EXPECT_EQ(unwrapped_const, 77);
}

/// @brief Verifies that expected<T&, E> handles unexpected errors, copy/move assignment, and rebinding.
TEST(expected, reference_unexpected_copy_move_and_rebind)
{
    // Setup
    auto first = 1;
    auto second = 2;
    auto err = tempest::expected<int&, int>(tempest::unexpected(99));

    // Assert initial error state
    EXPECT_FALSE(err.has_value());
    EXPECT_EQ(err.error(), 99);

    // Act: assign reference expected onto error state
    auto bound = tempest::expected<int&, int>(first);
    err = bound;

    // Assert rebind succeeded
    EXPECT_TRUE(err.has_value());
    EXPECT_EQ(&(*err), &first);

    // Act: rebind to another lvalue
    err = tempest::expected<int&, int>(second);
    EXPECT_EQ(&(*err), &second);

    // Act: assign error onto bound state
    err = tempest::unexpected(123);
    EXPECT_FALSE(err.has_value());
    EXPECT_EQ(err.error(), 123);
}

/// @brief Verifies that unwrap on an rvalue expected<T&, E> returns a reference to the original object.
TEST(expected, reference_unwrap_rvalue_preserves_identity)
{
    // Setup
    auto target = 55;
    auto make_ref = [&target]() -> tempest::expected<int&, int> {
        return target;
    };

    // Act
    auto& ref = tempest::unwrap(make_ref());
    ref = 88;

    // Assert
    EXPECT_EQ(&ref, &target);
    EXPECT_EQ(target, 88);
}

/// @brief Verifies that expected<T&, E> and unwrap work in constant evaluation contexts.
TEST(expected, reference_constexpr_evaluation)
{
    // Setup / Act
    static constexpr auto target = 19;
    constexpr auto ref_expected = tempest::expected<const int&, int>(target);
    constexpr const auto& unwrapped = tempest::unwrap(ref_expected);

    // Assert
    static_assert(ref_expected.has_value());
    static_assert(&unwrapped == &target);
    static_assert(unwrapped == 19);
    EXPECT_EQ(unwrapped, 19);
}
