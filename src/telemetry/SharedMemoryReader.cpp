#include "telemetry/SharedMemoryReader.h"

#include "telemetry/AcSharedMemory.h"

#include <algorithm>
#include <cstring>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace genxrace {

namespace {

template <size_t N>
QString fromWide(const wchar_t (&s)[N])
{
    size_t len = 0;
    while (len < N && s[len] != 0)
        ++len;
    return QString::fromWCharArray(s, qsizetype(len)).trimmed();
}

// Copies a page into a struct, zero-filling anything the mapped page does not cover.
template <typename T>
bool copyPage(const void *view, size_t size, T *out)
{
    if (!view)
        return false;
    std::memset(out, 0, sizeof(T));
    std::memcpy(out, view, std::min(size, sizeof(T)));
    return true;
}

} // namespace

SharedMemoryReader::~SharedMemoryReader()
{
    close();
}

bool SharedMemoryReader::openPage(const wchar_t *name, Page *page)
{
#ifdef Q_OS_WIN
    HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, name);
    if (!h)
        return false;
    const void *view = MapViewOfFile(h, FILE_MAP_READ, 0, 0, 0);
    if (!view) {
        CloseHandle(h);
        return false;
    }
    MEMORY_BASIC_INFORMATION info{};
    VirtualQuery(view, &info, sizeof(info));
    page->mapping = h;
    page->view = view;
    page->size = info.RegionSize;
    return true;
#else
    Q_UNUSED(name);
    Q_UNUSED(page);
    return false;
#endif
}

void SharedMemoryReader::closePage(Page *page)
{
#ifdef Q_OS_WIN
    if (page->view)
        UnmapViewOfFile(page->view);
    if (page->mapping)
        CloseHandle(page->mapping);
#endif
    *page = Page();
}

bool SharedMemoryReader::open()
{
    if (isOpen())
        return true;
    if (!openPage(L"Local\\acpmf_physics", &m_pages[0]) || !openPage(L"Local\\acpmf_graphics", &m_pages[1])
        || !openPage(L"Local\\acpmf_static", &m_pages[2])) {
        close();
        return false;
    }
    m_physics = m_pages[0].view;
    return true;
}

void SharedMemoryReader::close()
{
    for (Page &p : m_pages)
        closePage(&p);
    m_physics = nullptr;
}

bool SharedMemoryReader::readFrame(TelemetryFrame *f)
{
    if (!isOpen())
        return false;
    ac::Physics p;
    ac::Graphics g;
    copyPage(m_pages[0].view, m_pages[0].size, &p);
    copyPage(m_pages[1].view, m_pages[1].size, &g);

    f->status = g.status;
    f->sessionType = g.session;
    f->physicsPacket = p.packetId;
    f->completedLaps = g.completedLaps;
    f->position = g.position;
    f->currentTimeMs = g.iCurrentTime;
    f->lastTimeMs = g.iLastTime;
    f->bestTimeMs = g.iBestTime;
    f->sectorIndex = g.currentSectorIndex;
    f->lastSectorMs = g.lastSectorTime;
    f->sessionTimeLeftMs = g.sessionTimeLeft;
    f->normPos = g.normalizedCarPosition;
    f->inPit = g.isInPit != 0;
    f->inPitLane = g.isInPitLane != 0;
    f->tyresOut = p.numberOfTyresOut;
    f->speedKmh = p.speedKmh;
    f->throttle = p.gas;
    f->brake = p.brake;
    // steerAngle is the steering input from -1 to 1; GenXRace speaks in wheel degrees with a
    // 900 degree lock to lock wheel.
    f->steerDeg = p.steerAngle * 450.0f;
    f->gear = p.gear - 1;
    f->rpm = float(p.rpms);
    for (int w = 0; w < 4; ++w) {
        f->tyreCoreC[w] = p.tyreCoreTemperature[w];
        f->psi[w] = p.wheelsPressure[w];
        f->slip[w] = p.wheelSlip[w];
        // AC reports wear as a percentage of tread left (100 new) in most builds.
        const float wear = p.tyreWear[w];
        f->wear[w] = wear > 1.5f ? wear / 100.0f : wear;
        f->tyreInnerC[w] = p.tyreTempI[w];
        f->tyreMidC[w] = p.tyreTempM[w];
        f->tyreOuterC[w] = p.tyreTempO[w];
    }
    f->x = g.carCoordinates[0];
    f->z = g.carCoordinates[2];
    f->fuelL = p.fuel;
    f->airC = p.airTemp;
    f->roadC = p.roadTemp;
    f->grip = g.surfaceGrip;
    f->abs = p.abs;
    f->tc = p.tc;
    f->compound = fromWide(g.tyreCompound);
    return true;
}

bool SharedMemoryReader::readStatic(StaticInfo *info)
{
    if (!isOpen())
        return false;
    ac::Static s;
    copyPage(m_pages[2].view, m_pages[2].size, &s);
    info->carId = fromWide(s.carModel);
    info->trackId = fromWide(s.track);
    info->layout = fromWide(s.trackConfiguration);
    info->playerName = fromWide(s.playerName);
    info->sectorCount = s.sectorCount > 0 && s.sectorCount < 20 ? s.sectorCount : 3;
    info->trackLengthM = s.trackSPlineLength;
    info->maxRpm = s.maxRpm;
    info->maxFuelL = s.maxFuel;
    info->numCars = s.numCars;
    info->acVersion = fromWide(s.acVersion);
    return true;
}

} // namespace genxrace
