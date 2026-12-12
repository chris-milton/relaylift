// The terminal version's tests: the words for every relay of every machine,
// its controls, and its screen, drawn as text and driven by keys and clicks.

#include <QtTest>

#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/screen.hpp>

#include "descriptions.h"
#include "machine.h"
#include "view.h"

namespace {

// The view's frame as lines of text, as --snapshot prints it.
QStringList draw(View &view, int width = 200, int height = 60) {
    auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width), ftxui::Dimension::Fixed(height));
    view.setSize(width, height);
    ftxui::Render(screen, view.render());
    return QString::fromStdString(View::plainText(screen)).split('\n');
}

// Where on the frame this text first appears, in cells, or (-1, -1).
QPoint find(const QStringList &lines, const QString &text) {
    for (int y = 0; y < lines.size(); ++y)
        if (const int x = int(lines[y].indexOf(text)); x >= 0)
            return {x, y};
    return {-1, -1};
}

ftxui::Event click(QPoint at, ftxui::Mouse::Button button = ftxui::Mouse::Left) {
    ftxui::Mouse mouse;
    mouse.button = button;
    mouse.motion = ftxui::Mouse::Pressed;
    mouse.x = at.x();
    mouse.y = at.y();
    return ftxui::Event::Mouse("", mouse);
}

const Relay &relay(const Machine &m, const std::string &name) {
    for (int b = m.bankCount() - 1; b >= 0; --b)
        for (const auto &r : m.bank(b).relays())
            if (r.name == name)
                return r;
    static const Relay none{};
    return none;
}

// Runs the clock as a terminal would, until the machine stands.
bool runToRest(Machine &m, double seconds = 120) {
    for (double t = 0; t < seconds && m.running(); t += 1.0 / 30)
        m.tick(1.0 / 30);
    return !m.running();
}

} // namespace

class RelayLiftTuiTests : public QObject {
    Q_OBJECT

private slots:
    // Every relay on every machine, one car or two, at the floors it was
    // built for and at twenty, has words for what it does.
    void everyRelayIsDescribed() {
        for (int profile = 0; profile < int(profiles().size()); ++profile) {
            for (int cars : {1, 2}) {
                for (int floors : {0, MaxFloors}) {
                    Machine m;
                    m.setProfile(profile);
                    m.setCarCount(cars);
                    if (floors)
                        m.setFloors(floors);
                    for (int b = 0; b < m.bankCount(); ++b)
                        for (const auto &r : m.bank(b).relays())
                            QVERIFY2(!relayDescription(r.name, r.floor, m.group().profile().selector).empty(),
                                     qPrintable(QString("%1 on %2").arg(QString::fromStdString(r.name),
                                                                        QString::fromStdString(profiles()[profile].id))));
                }
            }
        }
        QVERIFY(relayDescription("ZZ", -1, SelectorKind::TapeAdvancer).empty());
        QCOMPARE(relayDescription("12US", 11, SelectorKind::RelayLogic).find("floor 12") != std::string::npos, true);
        QCOMPARE(relayDescription("B3D", 2, SelectorKind::RelayLogic),
                 std::string("Assignment relay: the dispatcher has given the down hall call at floor 3 to car B"));
        for (const auto &p : profiles()) {
            QVERIFY(machineName(p.id) != p.id);
            QVERIFY(!machineDescription(p.id).empty());
        }
    }

    // A car call wakes the clock; the car answers it, every relay's move is
    // logged, and the clock stops once the machine stands.
    void callsRunTheMachine() {
        Machine m;
        QVERIFY(!m.running());
        m.carCall(3);
        QVERIFY(m.running());
        QVERIFY(runToRest(m));
        QCOMPARE(m.car().nearestFloor(), 3);
        QVERIFY(!m.log().empty());
        QVERIFY(std::any_of(m.log().begin(), m.log().end(), [](const auto &e) { return e.relay == "U" && e.picked; }));
        QVERIFY(m.log().front().time >= m.log().back().time);

        m.togglePause();
        m.carCall(0);
        QVERIFY(!m.running());
        m.togglePause();
        QVERIFY(m.running());

        // A new machine starts its relays, and its log, again.
        m.nextProfile();
        QVERIFY(m.log().empty());
        QCOMPARE(m.group().profileIndex(), 1);
    }

    void handsOnRelays() {
        Machine m;
        const int saf = m.car().role(Elevator::SAF);
        QVERIFY(m.car().bank().relays()[saf].picked);
        m.forceRelay(1, saf, -1);
        QCOMPARE(View::stateOf(m.car().bank().relays()[saf]), View::State::WedgedOut);
        QVERIFY(m.anyForced());
        runToRest(m, 1);
        QVERIFY(!m.car().bank().relays()[saf].picked);
        m.releaseRelays();
        QVERIFY(!m.anyForced());
        runToRest(m, 5);
        QVERIFY(m.car().bank().relays()[saf].picked);
    }

    void callsAreTyped() {
        Machine m;
        m.setProfile(3); // the stepped selector, 12 floors
        QVERIFY(View::placeCalls(m, "c12 u3 d7 5"));
        m.advance(0.2);
        QVERIFY(m.car().carCall(11));
        QVERIFY(m.car().carCall(4));
        QVERIFY(m.group().hallPending(2, 1));
        QVERIFY(m.group().hallPending(6, -1));
        for (const char *bad : {"", "c13", "u12", "d1", "x3", "c0", "c", "c1x"})
            QVERIFY2(!View::placeCalls(m, bad), bad);
    }

    // The screen shows every relay: the selected car's in its panels and the
    // hoistway table, the group's hall call and dispatcher relays, with the
    // columns each machine has.
    void screenShowsTheRelays() {
        Machine m;
        View view(m);
        QStringList lines = draw(view);
        QString all = lines.join('\n');
        for (const char *text : {"Relay Lift", "Otis, 1950s", "Hoistway", "Relays", "Safety", "Drive", "Selector", "Doors",
                                 "Car ", "Machine room", "Sequence", "SAF", "1A", "AM", "DT"})
            QVERIFY2(all.contains(text), text);
        QVERIFY(!all.contains("FL US DS UL DL"));

        m.setProfile(3);
        m.setCarCount(2);
        all = draw(view).join('\n');
        for (const char *text : {"Stepped selector", "FL US DS UL DL", "AU AD BU BD", "Dispatch", "ISA", "HT", "SNU",
                                 "Stepper", "Car A's relays", "Car B"})
            QVERIFY2(all.contains(text), text);
        // The cursor's relay is described below.
        QVERIFY(all.contains("Phase relay"));
    }

    // Every relay of the selected car and the group is somewhere it can be
    // seen and clicked, even in a terminal of the size Windows opens.
    void smallTerminalsShowEveryRelay() {
        struct Case {
            int profile, cars, floors;
            bool passengers;
        };
        QList<Case> cases;
        for (int profile = 0; profile < int(profiles().size()); ++profile)
            for (int cars : {1, 2})
                cases << Case{profile, cars, 0, false};
        cases << Case{3, 2, MaxFloors, true} << Case{0, 2, MaxFloors, true};
        for (const Case &c : cases) {
            Machine m;
            m.setProfile(c.profile);
            m.setCarCount(c.cars);
            if (c.floors)
                m.setFloors(c.floors);
            if (c.passengers)
                m.togglePassengers();
            View view(m);
            for (int car = 0; car < c.cars; ++car) {
                m.selectCar(car);
                const QStringList lines = draw(view, 120, 30);
                const int expected = int(m.bank(0).relays().size() + m.bank(1 + car).relays().size());
                QVERIFY2(view.relaysOnScreen() == expected,
                         qPrintable(QString("%1, %2 cars, %3 floors, car %4: %5 of %6 relays on screen\n%7")
                                        .arg(QString::fromStdString(profiles()[c.profile].id))
                                        .arg(c.cars)
                                        .arg(m.floors())
                                        .arg(car)
                                        .arg(view.relaysOnScreen())
                                        .arg(expected)
                                        .arg(lines.join('\n'))));
            }
        }
    }

    // In a narrow terminal V turns between the car's readings and the
    // machine room; from 150 columns both are there.
    void narrowTerminalsTakeTurns() {
        Machine m;
        View view(m);
        QString all = draw(view, 120, 30).join('\n');
        QVERIFY(all.contains("Position") && !all.contains("Governor"));
        view.handle(ftxui::Event::Character('v'));
        all = draw(view, 120, 30).join('\n');
        QVERIFY(!all.contains("Position") && all.contains("Governor"));
        all = draw(view, 160, 45).join('\n');
        QVERIFY(all.contains("Position") && all.contains("Governor"));
    }

    void keysWorkTheMachine() {
        Machine m;
        View view(m);
        draw(view);
        view.handle(ftxui::Event::Character('5'));
        QVERIFY(m.running());
        m.advance(0.2);
        QVERIFY(m.car().carCall(4));

        // The cursor starts on the first relay; Enter holds it in, Delete
        // wedges it out, either again lets go, and H lets go of them all.
        const View::RelayRef first = view.cursor();
        view.handle(ftxui::Event::Return);
        QCOMPARE(m.bank(first.bank).relays()[first.relay].forced, 1);
        view.handle(ftxui::Event::Delete);
        QCOMPARE(m.bank(first.bank).relays()[first.relay].forced, -1);
        view.handle(ftxui::Event::Delete);
        QCOMPARE(m.bank(first.bank).relays()[first.relay].forced, 0);
        view.handle(ftxui::Event::Return);
        view.handle(ftxui::Event::Character('h'));
        QVERIFY(!m.anyForced());

        // The arrows go to the relays next to it on the screen.
        view.handle(ftxui::Event::ArrowRight);
        QVERIFY(!(view.cursor() == first));
        view.handle(ftxui::Event::ArrowLeft);
        QVERIFY(view.cursor() == first);
        draw(view);
        view.handle(ftxui::Event::ArrowDown);
        QVERIFY(!(view.cursor() == first));

        // Calls typed at the prompt.
        for (const char *key : {":", "u", "3"})
            view.handle(ftxui::Event::Character(key));
        view.handle(ftxui::Event::Return);
        m.advance(0.2);
        QVERIFY(m.group().hallPending(2, 1));

        view.handle(ftxui::Event::F1);
        QVERIFY(view.helpShown());
        QVERIFY(draw(view).join('\n').contains("Keyboard"));
        view.handle(ftxui::Event::Escape);
        QVERIFY(!view.helpShown());

        view.handle(ftxui::Event::Character('g'));
        QCOMPARE(m.carCount(), 2);
        QVERIFY(view.focus("SAF"));
        view.handle(ftxui::Event::Tab);
        QCOMPARE(m.selected(), 1);
        QCOMPARE(view.cursor().bank, 2);
        QCOMPARE(m.bank(2).relays()[view.cursor().relay].name, std::string("SAF"));

        QVERIFY(!view.quitRequested());
        view.handle(ftxui::Event::Character('q'));
        QVERIFY(view.quitRequested());
    }

    // The car-top buttons hold while the key repeats and let go after.
    void inspectionRunsWhileHeld() {
        Machine m;
        View view(m);
        view.handle(ftxui::Event::ArrowUpCtrl);
        QCOMPARE(m.car().inspectionRun(), 0);
        view.handle(ftxui::Event::Character('i'));
        view.handle(ftxui::Event::ArrowUpCtrl);
        QCOMPARE(m.car().inspectionRun(), 1);
        view.tick(0.3);
        QCOMPARE(m.car().inspectionRun(), 1);
        view.handle(ftxui::Event::ArrowUpCtrl);
        view.tick(0.5);
        QCOMPARE(m.car().inspectionRun(), 1);
        view.tick(0.2);
        QCOMPARE(m.car().inspectionRun(), 0);
    }

    // A click holds a relay in, a right click wedges it out; the buttons in
    // the hoistway table place calls.
    void clicksWorkTheMachine() {
        Machine m;
        View view(m);
        QStringList lines = draw(view);
        const QPoint saf = find(lines, "SAF");
        QVERIFY(saf.x() > 0);
        view.handle(click(saf));
        QCOMPARE(relay(m, "SAF").forced, 1);
        view.handle(click(saf, ftxui::Mouse::Right));
        QCOMPARE(relay(m, "SAF").forced, -1);
        view.handle(click(saf, ftxui::Mouse::Right));
        QCOMPARE(relay(m, "SAF").forced, 0);

        // The floor numbers are the car buttons; ▲ is the up hall button.
        lines = draw(view);
        const QPoint three = find(lines, " 3 ");
        QVERIFY(three.x() >= 0);
        view.handle(click({three.x() + 1, three.y()}));
        m.advance(0.2);
        QVERIFY(m.car().carCall(2));
        const int row = three.y();
        const int up = int(lines[row].indexOf("▲"));
        QVERIFY(up > 0);
        view.handle(click({up, row}));
        m.advance(0.2);
        QVERIFY(m.group().hallPending(2, 1));
    }
};

QTEST_GUILESS_MAIN(RelayLiftTuiTests)
#include "relaylift_tui_tests.moc"
