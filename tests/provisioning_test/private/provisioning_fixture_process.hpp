#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace tests
{
class Child
{
  public:
    Child(const std::filesystem::path &program, std::wstring command);
    ~Child();
    unsigned long status() const;
    void abort() const;

  private:
    struct State;
    std::unique_ptr<State> state;
};

class ObservedFixtureProcess
{
  public:
    explicit ObservedFixtureProcess(unsigned long id);
    ~ObservedFixtureProcess();
    void wait_for_exit() const;

  private:
    struct State;
    std::unique_ptr<State> state;
};

void simulate_recovery_after_restart(unsigned long boot_sequence);
} // namespace tests
