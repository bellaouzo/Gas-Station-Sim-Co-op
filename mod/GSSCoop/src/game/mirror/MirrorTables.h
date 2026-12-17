#pragma once
// The compiled-in tables of the field mirror and call forwarding (docs/systems/ADDING.md, "Generic pieces").
// Entries go on the wire by index: adding, removing or reordering one needs a k_protocol_version bump.
#include "platform/Config.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace gsscoop::game
{

enum class Target : std::uint8_t
{
    Singleton, // the one live object of the class, found by class on each machine (never by path)
    Entities,  // fields: every actor of the class in EntityRegistry; calls: the entity the function ran on
    Workers,   // fields only: the worker pawns by their WorkerShare ids (the client's paired copy or replica)
    Customers, // calls only: the host's customer the function ran on, the client's replica of it
};

using ConfigSwitch = bool platform::Config::*;

struct FieldEntry
{
    std::string_view name; // for logs
    Target target;
    const wchar_t* class_name;  // short class name; subclasses count
    std::string_view fields;    // property names, comma separated
    double period;              // seconds between the host's reads
    const wchar_t* after_apply; // full function path, called with default arguments after a client writes, on
                                // the written object if it is of the function's class, else on that class's
                                // live object; or nullptr
    ConfigSwitch gate;          // the entry's own switch, or nullptr for only CopyHostValues
    const char* changed_by;     // full path of a function that changes the fields: after it runs on the host
                                // they are read on the next tick, not at the period; or nullptr
};

struct CallEntry
{
    std::string_view path;         // the UFunction's full path, as HookRegistry takes it
    Target target;                 // Singleton: found by the function's class on the client
    bool block_local;              // clients skip their own calls of it (host-only logic)
    std::string_view keep_default; // parameters not sent, comma separated; the client leaves them at their default
    ConfigSwitch gate;             // the entry's own switch, or nullptr for only RepeatHostEvents
};

std::span<const FieldEntry> field_entries();
std::span<const CallEntry> call_entries();

bool entry_on(const platform::Config& config, bool table_on, ConfigSwitch gate);

// "TrafficManagerSubsystem" from "/Script/GSS2.TrafficManagerSubsystem:SetFuelSellPrice"
std::wstring class_of_path(std::string_view function_path);

} // namespace gsscoop::game
