/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "../deskflow/MockEventQueue.h"
#include "base/Log.h"
#include "client/Client.h"
#include "common/PlatformInfo.h"
#include "common/Settings.h"
#include "deskflow/Computer.h"
#include "deskflow/OptionTypes.h"
#include "deskflow/PlatformComputer.h"
#include "net/ISocketFactory.h"

#include <QTemporaryDir>
#include <QTest>

namespace {

class NoSockets final : public ISocketFactory
{
public:
  IDataSocket *create(IArchNetwork::AddressFamily, SecurityLevel) const override
  {
    qFatal("unexpected connection");
  }

  IListenSocket *createListen(IArchNetwork::AddressFamily, SecurityLevel) const override
  {
    qFatal("unexpected listener");
  }
};

// Exercise the real Client and Computer without opening an OS input device.
class RecordingComputer final : public PlatformComputer
{
public:
  using PlatformComputer::PlatformComputer;

  void fakeMouseMove(int32_t x, int32_t y) override
  {
    position = {x, y};
    trace += 'M';
  }

  void fakeMouseButton(ButtonID, bool pressed) override
  {
    trace += pressed ? 'D' : 'U';
  }
  void fakeMouseRelativeMove(int32_t, int32_t) const override
  {
    trace += 'R';
  }
  void fakeMouseWheel(ScrollDelta) const override
  {
    trace += 'W';
  }
  void enter() override
  {
    trace += 'E';
  }
  void leave() override
  {
    trace += 'L';
  }
  bool isPrimary() const override
  {
    return false;
  }
  bool canLeave() override
  {
    return true;
  }
  void getCursorPos(int32_t &x, int32_t &y) const override
  {
    x = position.x();
    y = position.y();
  }
  void *getEventTarget() const override
  {
    return const_cast<RecordingComputer *>(this);
  }
  bool setClipboard(ClipboardID, const IClipboard *) override
  {
    return true;
  }
  bool getClipboard(ClipboardID, IClipboard *) const override
  {
    return false;
  }
  void checkClipboards() override
  {
    ++clipboardChecks;
  }
  void getShape(int32_t &, int32_t &, int32_t &, int32_t &) const override
  {
  }
  void reconfigure(uint32_t) override
  {
  }
  uint32_t activeSides() override
  {
    return 0;
  }
  void warpCursor(int32_t, int32_t) override
  {
    QFAIL("unexpected cursor warp");
  }
  uint32_t registerHotKey(KeyID, KeyModifierMask) override
  {
    return 0;
  }
  void unregisterHotKey(uint32_t) override
  {
  }
  void fakeInputBegin() override
  {
  }
  void fakeInputEnd() override
  {
  }
  int32_t getJumpZoneSize() const override
  {
    return 0;
  }
  bool isAnyMouseButtonDown(uint32_t &) const override
  {
    return false;
  }
  void getCursorCenter(int32_t &, int32_t &) const override
  {
  }
  void updateKeyMap() override
  {
  }
  void updateKeyState() override
  {
  }
  void setHalfDuplexMask(KeyModifierMask) override
  {
  }
  void fakeAllKeysUp() override
  {
    ++keyReleases;
  }
  void enable() override
  {
  }
  void disable() override
  {
  }
  void openScreensaver(bool) override
  {
  }
  void closeScreensaver() override
  {
  }
  void screensaver(bool) override
  {
  }
  void resetOptions() override
  {
  }
  void setOptions(const OptionsList &) override
  {
  }
  void setSequenceNumber(uint32_t) override
  {
  }
  std::string getSecureInputApp() const override
  {
    return {};
  }
  void updateButtons() override
  {
  }
  IKeyState *getKeyState() const override
  {
    return nullptr;
  }
  void handleSystemEvent(const Event &) override
  {
  }

  mutable QByteArray trace;
  QPoint position;
  int clipboardChecks = 0;
  int keyReleases = 0;
};

void sendMouseMessages(Client &client)
{
  client.mouseMove(42, 73);
  client.mouseDown(kButtonLeft);
  client.mouseRelativeMove(3, -2);
  client.mouseUp(kButtonLeft);
  client.mouseWheel(0, 120);
}

} // namespace

class ClientPointerTests : public QObject
{
  Q_OBJECT

private Q_SLOTS:
  void initTestCase()
  {
    QVERIFY(m_settings.isValid());
    // Settings performs migrations on first access, including access from
    // setSettingsFile(). Redirect both roots before creating the singleton.
    QVERIFY(qputenv("XDG_CONFIG_HOME", m_settings.path().toUtf8()));
    QVERIFY(qputenv("XDG_STATE_HOME", m_settings.path().toUtf8()));
    QVERIFY(Settings::settingsFile().startsWith(m_settings.path() + '/'));
    Settings::setValue(Settings::Core::EnableEnterCommand, false);
    Settings::setValue(Settings::Core::EnableExitCommand, false);
  }

  void pointerOwner()
  {
    const bool preserve = qgetenv("DESKFLOW_MAC_LOCAL_POINTER") == "1";
    QCOMPARE(deskflow::platform::preserveMacClientPointer(), preserve);
    MockEventQueue events;
    auto *device = new RecordingComputer(&events);
    deskflow::Computer computer(device, &events);
    Client client(&events, "client", NetworkAddress{}, new NoSockets, &computer);
    computer.enable();
    client.setOptions({kOptionClipboardSharing, 0});

    const QByteArray idle = preserve ? "" : "MDRUW";
    sendMouseMessages(client);
    QCOMPARE(device->trace, idle);

    device->trace.clear();
    client.enter(90, 10, 1, 0, false);
    QCOMPARE(device->trace, "ME");
    QCOMPARE(device->position, QPoint(90, 10));
    sendMouseMessages(client);
    QCOMPARE(device->trace, "MEMDRUW");
    QVERIFY(client.leave());
    QCOMPARE(device->trace, "MEMDRUWL");
    QCOMPARE(device->clipboardChecks, 1);
    QCOMPARE(device->keyReleases, 1);

    device->position = {312, 135};
    device->trace.clear();
    sendMouseMessages(client);
    QCOMPARE(device->trace, idle);
    QCOMPARE(device->position, preserve ? QPoint(312, 135) : QPoint(42, 73));

    // Disable while still entered, without a preceding Client::leave().
    device->trace.clear();
    client.enter(20, 30, 2, 0, false);
    computer.disable();
    QCOMPARE(device->trace, "MEL");
    computer.enable();
    device->trace.clear();
    sendMouseMessages(client);
    QCOMPARE(device->trace, idle);
    client.enter(40, 50, 3, 0, false);
    QCOMPARE(device->position, QPoint(40, 50));
    computer.disable();
    QCOMPARE(device->clipboardChecks, 3);
    QCOMPARE(device->keyReleases, 3);
  }

  void relativeRestore()
  {
    MockEventQueue events;
    auto *device = new RecordingComputer(&events);
    deskflow::Computer computer(device, &events);
    Client client(&events, "client", NetworkAddress{}, new NoSockets, &computer);
    computer.enable();
    client.setOptions({kOptionClipboardSharing, 0, kOptionRelativeMouseMoves, 1});
    client.enter(100, 40, 1, 0, false);
    client.mouseMove(70, 85);
    QVERIFY(client.leave());
    device->position = {90, 12};
    client.enter(4, 5, 2, 0, false);
    QCOMPARE(device->position, QPoint(70, 85));
    computer.disable();
  }

private:
  Log m_log;
  QTemporaryDir m_settings;
};

QTEST_GUILESS_MAIN(ClientPointerTests)
#include "ClientPointerTests.moc"
