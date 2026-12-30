// Universal Chess Interface front end.
#pragma once

#include <atomic>
#include <iosfwd>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "search.h"

namespace titan {

class Uci {
   public:
    explicit Uci(std::ostream& out) : out_(out) {}
    ~Uci() { stop_worker(); }

    // Handles one command line. Returns false after "quit".
    bool execute(const std::string& line);
    void loop(std::istream& in);

    const Position& position() const { return pos_; }

   private:
    void set_position(std::istringstream& args);
    void go(std::istringstream& args);
    void run_perft(Position pos, int depth);
    void run_search(Position pos);
    void set_option(std::istringstream& args);
    void stop_worker();
    void send(const std::string& text);
    void set_int(const std::string& value, int& out, int low, int high);

    std::ostream&     out_;
    std::mutex        outMutex_;
    Position          pos_;
    std::thread       worker_;
    std::atomic<bool> stop_{false};  // aborts perft
    Search            search_;
    Limits            limits_;
    int               moveOverhead_ = 30;
    bool              ownBook_ = false;
    bool              gambits_ = false;
};

}  // namespace titan
