#pragma once

#include <vector>

namespace sp {

class IAlgorithm {
 public:
  virtual ~IAlgorithm() = default;

  virtual void step() = 0;
  virtual void run() = 0;
  virtual void runFast() = 0;

  virtual bool finished() const = 0;

  virtual const std::vector<double>& distances() const = 0;
  virtual const std::vector<int>& predecessors() const = 0;
};

}  // namespace sp
