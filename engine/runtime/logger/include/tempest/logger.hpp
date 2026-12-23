#ifndef tempest_logger_logger_hpp
#define tempest_logger_logger_hpp

#include <tempest/concepts.hpp>
#include <tempest/int.hpp>
#include <tempest/mutex.hpp>
#include <tempest/source_location.hpp>
#include <tempest/span.hpp>
#include <tempest/string_view.hpp>
#include <tempest/vector.hpp>

namespace tempest
{
    enum class log_level : uint8_t
    {
        trace,
        debug,
        info,
        warn,
        error,
        critical,
        fatal,
    };

    struct log_record
    {
        log_level level;
        uint64_t timestamp_ns;
        uint32_t thread_id;
        string_view message;
        source_location source;
    };

    class TEMPEST_LOGGER_API log_sink
    {
      public:
        explicit log_sink(log_level min_level = log_level::trace, log_level max_level = log_level::fatal);
        log_sink(const log_sink&) = delete;
        log_sink(log_sink&&) noexcept = delete;
        virtual ~log_sink() = default;

        log_sink& operator=(const log_sink&) = delete;
        log_sink& operator=(log_sink&&) noexcept = delete;

        void log(const log_record& record);
        void log(log_level level, string_view message, source_location location);

      protected:
        virtual void do_log(const log_record& record) = 0;

      private:
        log_level _min_level;
        log_level _max_level;
    };

    class TEMPEST_LOGGER_API stdout_log_sink : public log_sink
    {
      public:
        using log_sink::log_sink;

      protected:
        void do_log(const log_record& record) override;
    };

    class TEMPEST_LOGGER_API mt_stdout_log_sink final : public stdout_log_sink
    {
      public:
        using stdout_log_sink::stdout_log_sink;

      protected:
        void do_log(const log_record& record) override;

      private:
        mutex _mutex;
    };

    namespace detail
    {
        TEMPEST_LOGGER_API auto capture_wall_clock_base() noexcept -> int64_t;
    }

    class TEMPEST_LOGGER_API logger
    {
      public:
        logger();
        logger(const logger&) = delete;
        logger(logger&& other) noexcept;

        template <typename... Sinks>
            requires(sizeof...(Sinks) > 0 && (derived_from<remove_cvref_t<Sinks>, log_sink> && ...))
        explicit(sizeof...(Sinks) == 1) logger(Sinks&&... sinks);

        explicit logger(span<log_sink*> sinks);

        ~logger() = default;

        auto operator=(const logger&) -> logger& = delete;
        auto operator=(logger&& other) noexcept -> logger&;

        void add_sink(log_sink& sink);
        void remove_sink(log_sink& sink);

        [[nodiscard]] auto wall_clock_base() const noexcept -> int64_t;

        void trace(string_view message, source_location location = source_location::current());
        void debug(string_view message, source_location location = source_location::current());
        void info(string_view message, source_location location = source_location::current());
        void warn(string_view message, source_location location = source_location::current());
        void error(string_view message, source_location location = source_location::current());
        void critical(string_view message, source_location location = source_location::current());
        void fatal(string_view message, source_location location = source_location::current());

      private:
        void do_log(log_level level, string_view message, source_location location);

        mutable shared_mutex _mutex;
        vector<log_sink*> _sinks;
        int64_t _wall_clock_base{0};
    };

    template <typename... Sinks>
        requires(sizeof...(Sinks) > 0 && (derived_from<remove_cvref_t<Sinks>, log_sink> && ...))
    logger::logger(Sinks&&... sinks)
        : _wall_clock_base{detail::capture_wall_clock_base()}
    {
        // Store pointers to the sinks
        (_sinks.push_back(&sinks), ...);
    }
} // namespace tempest

#endif // tempest_logger_logger_hpp
