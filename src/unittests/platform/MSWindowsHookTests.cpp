/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Contributors
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "base/DirectionTypes.h"
#include "platform/MSWindowsHook.h"

#include <QTest>

// Feed records directly to the dispatcher. Never install a hook or send OS input.
class MSWindowsHookTests : public QObject
{
  Q_OBJECT

  static constexpr auto localMouse = "DESKFLOW_LOCAL_INJECTED_MOUSE";
  MSWindowsHook m_hook;

  void configure(const QByteArray &setting, EHookMode mode)
  {
    if (setting.isNull())
      qunsetenv(localMouse);
    else
      qputenv(localMouse, setting);

    MSG msg;
    PeekMessage(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE); // create the test thread's message queue
    QCOMPARE(m_hook.init(GetCurrentThreadId()), 1);
    m_hook.setZone(-1920, 0, 3840, 1080, 1);
    m_hook.setSides(static_cast<uint32_t>(DirectionMask::LeftMask));
    m_hook.setMode(mode);
  }

  static bool nextMessage(MSG &msg)
  {
    return PeekMessage(&msg, reinterpret_cast<HWND>(-1), DESKFLOW_MSG_MOUSE_BUTTON, DESKFLOW_HOOK_LAST_MSG, PM_REMOVE);
  }

private Q_SLOTS:
  void cleanup()
  {
    MSG msg;
    while (nextMessage(msg)) {
    }
    m_hook.cleanup();
    qunsetenv(localMouse);
  }

  void localPointerScope_data()
  {
    QTest::addColumn<QByteArray>("setting");
    QTest::addColumn<bool>("enabled");
    QTest::newRow("default") << QByteArray() << false;
    QTest::newRow("disabled") << QByteArray("0") << false;
    QTest::newRow("invalid") << QByteArray("true") << false;
    QTest::newRow("enabled") << QByteArray("1") << true;
  }

  void localPointerScope()
  {
    QFETCH(QByteArray, setting);
    QFETCH(bool, enabled);
    configure(setting, kHOOK_RELAY_EVENTS);
    QCOMPARE(MSWindowsHook::canPreserveLocalPointer(true, true, true, L"Default"), enabled);
    QVERIFY(!MSWindowsHook::canPreserveLocalPointer(false, true, true, L"Default"));
    QVERIFY(!MSWindowsHook::canPreserveLocalPointer(true, false, true, L"Default"));
    QVERIFY(!MSWindowsHook::canPreserveLocalPointer(true, true, false, L"Default"));
    QVERIFY(!MSWindowsHook::canPreserveLocalPointer(true, true, true, L"Other"));
    QVERIFY(!MSWindowsHook::canPreserveLocalPointer(true, true, true, L""));
  }

  void edge_data()
  {
    QTest::addColumn<QByteArray>("setting");
    QTest::addColumn<unsigned>("flags");
    QTest::addColumn<bool>("expectedSwitchRequest");
    QTest::newRow("default") << QByteArray() << 1u << true;
    QTest::newRow("disabled") << QByteArray("0") << 1u << true;
    QTest::newRow("invalid") << QByteArray("yes") << 1u << true;
    QTest::newRow("physical") << QByteArray("1") << 0u << true;
    QTest::newRow("unrelated-flag") << QByteArray("1") << 0x80u << true;
    QTest::newRow("injected") << QByteArray("1") << 1u << false;
    QTest::newRow("injected-lower-integrity") << QByteArray("1") << 3u << false;
  }

  void edge()
  {
    QFETCH(QByteArray, setting);
    QFETCH(unsigned, flags);
    QFETCH(bool, expectedSwitchRequest);
    configure(setting, kHOOK_WATCH_JUMP_ZONE);
    MSLLHOOKSTRUCT event{};
    event.pt = {-1920, 500};
    event.flags = flags;
    QCOMPARE(m_hook.handleMouseEvent(WM_MOUSEMOVE, event), expectedSwitchRequest);
    MSG msg;
    QCOMPARE(nextMessage(msg), expectedSwitchRequest);
    if (expectedSwitchRequest) {
      QCOMPARE(msg.message, UINT(DESKFLOW_MSG_MOUSE_MOVE));
      QCOMPARE(static_cast<int32_t>(msg.wParam), -1920);
    }
    QVERIFY(!nextMessage(msg));
  }

  void locked()
  {
    configure("1", kHOOK_WATCH_JUMP_ZONE);
    m_hook.setSides(0);
    MSLLHOOKSTRUCT event{};
    event.pt = {-1920, 500};
    QVERIFY(!m_hook.handleMouseEvent(WM_MOUSEMOVE, event));
    MSG msg;
    QVERIFY(nextMessage(msg));
    QCOMPARE(msg.message, UINT(DESKFLOW_MSG_MOUSE_MOVE));
    event.flags = LLMHF_INJECTED;
    QVERIFY(!m_hook.handleMouseEvent(WM_MOUSEMOVE, event));
    QVERIFY(!nextMessage(msg));
  }

  void relay()
  {
    configure("1", kHOOK_RELAY_EVENTS);
    MSLLHOOKSTRUCT event{};
    MSG msg;
    for (auto type :
         {WM_MOUSEMOVE, WM_NCMOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_RBUTTONDOWN, WM_RBUTTONUP, WM_MBUTTONDOWN,
          WM_MBUTTONUP, WM_XBUTTONDOWN, WM_XBUTTONUP, WM_MOUSEWHEEL, WM_MOUSEHWHEEL}) {
      const auto move = type == WM_MOUSEMOVE || type == WM_NCMOUSEMOVE;
      const auto wheel = type == WM_MOUSEWHEEL || type == WM_MOUSEHWHEEL;
      event.pt = {-321, 427};
      event.mouseData = MAKELONG(0, wheel ? -120 : 1);
      event.flags = LLMHF_INJECTED;
      QVERIFY(!m_hook.handleMouseEvent(type, event));
      if (move) {
        QVERIFY(nextMessage(msg));
        QCOMPARE(msg.message, UINT(DESKFLOW_MSG_MOUSE_BASELINE));
        QCOMPARE(static_cast<int32_t>(msg.wParam), -321);
        QCOMPARE(static_cast<int32_t>(msg.lParam), 427);
      }
      QVERIFY(!nextMessage(msg));

      event.flags = 0;
      QVERIFY(m_hook.handleMouseEvent(type, event));
      QVERIFY(nextMessage(msg));
      const UINT expected = move    ? DESKFLOW_MSG_MOUSE_MOVE
                            : wheel ? DESKFLOW_MSG_MOUSE_WHEEL
                                    : DESKFLOW_MSG_MOUSE_BUTTON;
      QCOMPARE(msg.message, expected);
      QVERIFY(!nextMessage(msg));
    }
  }

  void defaultRelay()
  {
    configure({}, kHOOK_RELAY_EVENTS);
    MSLLHOOKSTRUCT event{};
    event.flags = LLMHF_INJECTED;
    MSG msg;
    QVERIFY(m_hook.handleMouseEvent(WM_LBUTTONDOWN, event));
    QVERIFY(nextMessage(msg));
    QCOMPARE(msg.message, UINT(DESKFLOW_MSG_MOUSE_BUTTON));
    QVERIFY(m_hook.handleMouseEvent(WM_LBUTTONUP, event));
    QVERIFY(nextMessage(msg));
    QCOMPARE(msg.message, UINT(DESKFLOW_MSG_MOUSE_BUTTON));
    QVERIFY(!nextMessage(msg));
  }

  void disabledHook()
  {
    configure("1", kHOOK_DISABLE);
    MSLLHOOKSTRUCT event{};
    event.flags = LLMHF_INJECTED;
    MSG msg;
    QVERIFY(!m_hook.handleMouseEvent(WM_MOUSEMOVE, event));
    QVERIFY(!m_hook.handleMouseEvent(WM_LBUTTONDOWN, event));
    QVERIFY(!m_hook.handleMouseEvent(WM_LBUTTONUP, event));
    QVERIFY(!nextMessage(msg));
  }
};

QTEST_APPLESS_MAIN(MSWindowsHookTests)
#include "MSWindowsHookTests.moc"
