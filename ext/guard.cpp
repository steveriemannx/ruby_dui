// Liveness tracking for Ruby wrappers around dui objects.
//
// dui owns every window and control it creates: a Box destroys its children and a
// Window deletes its root box before deleting itself. The Ruby side therefore never
// owns anything -- the wrapper is a pure handle -- which means a Ruby wrapper can
// outlive the C++ object it points at. Every bound method has to be checked.
//
// The check is built on dui's own liveness token rather than on a destructor hook.
// SupportWeakCallback holds a shared_ptr<WeakFlag> and hands out weak_ptrs; when the
// object dies the strong count drops and the weak_ptr expires. Reading an expired
// weak_ptr touches only the control block, never the object -- so it stays valid even
// after the object's storage is gone. That is precisely what makes this safe where a
// "has this been deleted?" pointer check would not be.

#include "dui_ruby.h"

#include <mutex>
#include <unordered_map>

namespace dui_ruby
{

namespace
{

/** How many Note() calls between sweeps.
 *
 * The table is keyed by address and entries for dead objects are harmless, but leaving
 * them would make it grow with the number of objects ever created rather than the
 * number alive. Sweeping every so often keeps it proportional to the live set.
 */
constexpr std::size_t kSweepInterval = 256;

class GuardTable
{
public:
    static GuardTable& Instance()
    {
        static GuardTable table;
        return table;
    }

    void Note(const void* object, std::weak_ptr<ui::WeakFlag> flag)
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        m_flags[object] = std::move(flag);

        if (++m_notes_since_sweep >= kSweepInterval)
        {
            m_notes_since_sweep = 0;
            SweepLocked();
        }
    }

    bool Alive(const void* object) const
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        auto found = m_flags.find(object);
        if (found == m_flags.end())
        {
            return false;
        }
        return !found->second.expired();
    }

    void Sweep()
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        SweepLocked();
    }

    std::size_t Size() const
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        return m_flags.size();
    }

private:
    void SweepLocked()
    {
        for (auto it = m_flags.begin(); it != m_flags.end();)
        {
            if (it->second.expired())
            {
                it = m_flags.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    mutable std::mutex m_mutex;
    std::unordered_map<const void*, std::weak_ptr<ui::WeakFlag>> m_flags;
    std::size_t m_notes_since_sweep = 0;
};

} // namespace

void Note(const void* object, std::weak_ptr<ui::WeakFlag> flag)
{
    if (object == nullptr)
    {
        return;
    }
    GuardTable::Instance().Note(object, std::move(flag));
}

bool Alive(const void* object)
{
    if (object == nullptr)
    {
        return false;
    }
    return GuardTable::Instance().Alive(object);
}

void Sweep()
{
    GuardTable::Instance().Sweep();
}

std::size_t GuardSize()
{
    return GuardTable::Instance().Size();
}

} // namespace dui_ruby
