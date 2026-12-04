#pragma once

#include "telemetry/TelemetryFrame.h"

namespace genxrace {

// Opens AC's three shared memory pages read-only (OpenFileMappingW with FILE_MAP_READ) and copies
// them into GenXRace values. Nothing is ever written to them.
class SharedMemoryReader
{
public:
    SharedMemoryReader() = default;
    ~SharedMemoryReader();
    SharedMemoryReader(const SharedMemoryReader &) = delete;
    SharedMemoryReader &operator=(const SharedMemoryReader &) = delete;

    // True when all three pages are open. Cheap to call while AC is closed.
    bool open();
    void close();
    bool isOpen() const { return m_physics != nullptr; }

    // Copies the physics and graphics pages. False when AC went away.
    bool readFrame(TelemetryFrame *frame);
    bool readStatic(StaticInfo *info);

private:
    struct Page
    {
        void *mapping = nullptr;
        const void *view = nullptr;
        size_t size = 0;
    };
    bool openPage(const wchar_t *name, Page *page);
    void closePage(Page *page);

    Page m_pages[3];
    const void *m_physics = nullptr;
};

} // namespace genxrace
