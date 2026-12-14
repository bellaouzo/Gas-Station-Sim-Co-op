#include "DecalDesignSync.h"

namespace gsscoop::core
{

void DecalDesignSync::rebase(const std::vector<DecalDesign>& here)
{
    m_known.clear();
    for (const DecalDesign& d : here)
    {
        m_known.insert(d.name);
    }
    m_based = true;
}

std::vector<DecalDesign> DecalDesignSync::bought_here(const std::vector<DecalDesign>& here)
{
    std::vector<DecalDesign> fresh;
    if (!m_based)
    {
        return fresh;
    }
    for (const DecalDesign& d : here)
    {
        // One the session holds but this machine hadn't added yet arrived from elsewhere at the same time.
        if (m_known.insert(d.name).second && !in_session(d.name) && d.valid())
        {
            fresh.push_back(d);
        }
    }
    return fresh;
}

bool DecalDesignSync::add(const DecalDesign& design)
{
    if (!design.valid() || m_session.size() >= k_max_decal_designs || !m_session_names.insert(design.name).second)
    {
        return false;
    }
    m_session.push_back(design);
    return true;
}

bool DecalDesignSync::receive(const std::vector<DecalDesign>& list)
{
    bool fresh = false;
    for (const DecalDesign& d : list)
    {
        fresh = add(d) || fresh;
    }
    return fresh;
}

std::vector<DecalDesign> DecalDesignSync::missing(const std::vector<DecalDesign>& here) const
{
    std::set<std::string> have;
    for (const DecalDesign& d : here)
    {
        have.insert(d.name);
    }
    std::vector<DecalDesign> out;
    for (const DecalDesign& d : m_session)
    {
        if (!have.contains(d.name))
        {
            out.push_back(d);
        }
    }
    return out;
}

void DecalDesignSync::applied(const DecalDesign& design)
{
    m_known.insert(design.name);
}

void DecalDesignSync::reset()
{
    m_session.clear();
    m_session_names.clear();
    m_known.clear();
    m_based = false;
}

} // namespace gsscoop::core
