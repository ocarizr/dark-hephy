#pragma once
#include <memory>
#include <typeinfo>
#include <utility>

namespace dh
{
// Retains the observation the provider must revalidate during execution.
class SourceProof
{
    struct Observation
    {
        virtual ~Observation() = default;
        virtual bool equals(const Observation &other) const = 0;
    };

    template <typename T> struct Recorded final : Observation
    {
        explicit Recorded(T evidence) : evidence(std::move(evidence))
        {
        }

        bool equals(const Observation &other) const override
        {
            const auto *record = dynamic_cast<const Recorded *>(&other);
            return record && evidence == record->evidence;
        }

        T evidence;
    };

  public:
    template <typename T> static SourceProof capture(T evidence)
    {
        SourceProof proof;
        proof.observation = std::make_shared<const Recorded<T>>(std::move(evidence));
        return proof;
    }

    template <typename T> const T &value() const
    {
        const auto *record = dynamic_cast<const Recorded<T> *>(observation.get());
        if (!record)
        {
            throw std::bad_cast{};
        }

        return record->evidence;
    }

    explicit operator bool() const
    {
        return static_cast<bool>(observation);
    }

    bool operator==(const SourceProof &other) const
    {
        if (!observation || !other.observation)
        {
            return observation == other.observation;
        }

        return observation->equals(*other.observation);
    }

  private:
    std::shared_ptr<const Observation> observation;
};
} // namespace dh
