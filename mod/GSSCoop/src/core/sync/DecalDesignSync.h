#pragma once
#include "core/protocol/DecalMessages.h"

#include <set>
#include <string>
#include <vector>

namespace gsscoop::core
{

// The pure part of sharing the airbrush designs players buy (docs/systems/tools.md, "Implemented: sticker
// designs"). One list for the station, as the save keeps it. A design is only ever added, never removed.
class DecalDesignSync
{
  public:
    // A new game state's list, read once it has loaded: nothing in it was bought this session.
    void rebase(const std::vector<DecalDesign>& here);
    bool based() const { return m_based; }

    // What this machine's list gained since the last poll that this sync didn't put there: its own player
    // bought it. Each design comes back once.
    std::vector<DecalDesign> bought_here(const std::vector<DecalDesign>& here);

    // host: true the first time a design joins the session's list
    bool add(const DecalDesign& design);
    const std::vector<DecalDesign>& session() const { return m_session; }
    bool in_session(const std::string& name) const { return m_session_names.contains(name); }

    // client: the host's list; true if it held anything new
    bool receive(const std::vector<DecalDesign>& list);

    // The session's designs this machine's list still lacks, to add to it.
    std::vector<DecalDesign> missing(const std::vector<DecalDesign>& here) const;
    // The design is in this machine's list now, put there by this sync.
    void applied(const DecalDesign& design);

    void reset();

  private:
    std::vector<DecalDesign> m_session;
    std::set<std::string> m_session_names;
    std::set<std::string> m_known; // in this machine's list, or about to be
    bool m_based{};
};

} // namespace gsscoop::core
