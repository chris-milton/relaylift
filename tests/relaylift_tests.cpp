#include <algorithm>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "elevator.h"
#include "theme.h"
#include "translator.h"

namespace {

template <typename Done>
bool runUntil(Group &g, Done done, double seconds) {
    for (double t = 0; t < seconds; t += 0.01) {
        g.advance(0.01);
        if (done())
            return true;
    }
    return false;
}

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
// Every item of that name, in the order the window builds them.
QList<QQuickItem *> items(QQuickItem *from, const QString &name) {
    QList<QQuickItem *> found;
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            found << child;
        found << items(child, name);
    }
    return found;
}

QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class RelayLiftTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    // On every machine the car runs to a car call, stops at the sill (as
    // closely as that machine could), opens its doors and cancels the call.
    void carCallRunsAndStops() {
        for (int profile : {0, 1, 2, 3}) {
            for (int target : {1, 2, 5}) {
                Group g;
                g.configure(profile, 1);
                Elevator &e = g.car(0);
                e.registerCarCall(target);
                QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
                const double error = e.position() - target * g.profile().floorHeight;
                QVERIFY2(std::abs(error) < (profile == 2 ? 0.03 : 0.010), qPrintable(QString::number(error)));
                QVERIFY(!e.carCall(target));
                QVERIFY(!e.picked(Elevator::U));
                QVERIFY(!e.picked(Elevator::BK));
            }
        }
    }

    void downRunStopsToo() {
        for (int profile : {0, 1, 2, 3}) {
            Group g;
            g.configure(profile, 1);
            Elevator &e = g.car(0);
            e.registerCarCall(4);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
            QVERIFY(runUntil(g, [&] { return e.door() <= 0; }, 30));
            e.registerCarCall(1);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
            QVERIFY(std::abs(e.position() - g.profile().floorHeight) < (profile == 2 ? 0.03 : 0.010));
        }
    }

    // The relays sequence in the order the controller wires them: the MG set
    // before the generator is ready, preference before direction, the brake
    // before the accelerating contactors, which go in one after another.
    void startingSequence() {
        Group g;
        Elevator &e = g.car(0);
        e.registerCarCall(5);
        QStringList order;
        runUntil(g, [&] {
            for (const auto &event : g.takeEvents())
                if (event.picked && event.bank == 1)
                    order << QString::fromStdString(e.bank().relays()[event.relay].name);
            return e.picked(Elevator::A3);
        }, 30);
        auto before = [&](const char *a, const char *b) { return order.indexOf(a) >= 0 && order.indexOf(a) < order.indexOf(b); };
        QVERIFY2(before("MG", "GR"), qPrintable(order.join(' ')));
        QVERIFY(before("GR", "U"));
        QVERIFY(before("UP", "U"));
        QVERIFY(before("U", "BK"));
        QVERIFY(before("BK", "1A"));
        QVERIFY(before("1A", "2A"));
        QVERIFY(before("2A", "3A"));
    }

    // Westinghouse: the advance carriage runs out a slowdown distance ahead,
    // and the up pawl catches the target floor's stop unit, holding the
    // carriage there while the car closes on it.
    void pawlCatchesTheFloorStop() {
        Group g;
        g.configure(1, 1);
        Elevator &e = g.car(0);
        const double H = g.profile().floorHeight;
        e.registerCarCall(6);
        QVERIFY(runUntil(g, [&] { return e.pawlEngaged(); }, 60));
        QVERIFY(e.picked(Elevator::UPL));
        QCOMPARE(e.advancerFloor(), 6);
        QCOMPARE(e.carriage(), 6 * H);
        QVERIFY(e.position() < 6 * H - 2.0);
        QVERIFY(!e.has(Elevator::A1));
        QVERIFY(!e.has(Elevator::ST));
    }

    // The AC car: no MG set, a fast and a slow winding, and floor relays
    // notched over by the hoistway cams.
    void camsNotchTheFloorRelays() {
        Group g;
        g.configure(2, 1);
        Elevator &e = g.car(0);
        QVERIFY(!e.has(Elevator::MG));
        QVERIFY(!e.has(Elevator::RL));
        e.registerCarCall(4);
        QList<int> notched;
        bool slowWinding = false;
        runUntil(g, [&] {
            for (const auto &event : g.takeEvents()) {
                const auto &relay = e.bank().relays()[event.relay];
                if (event.bank == 1 && event.picked && relay.name.size() > 2 && relay.name.substr(relay.name.size() - 2) == "FL")
                    notched << relay.floor;
            }
            slowWinding |= e.picked(Elevator::SW) && !e.picked(Elevator::FW);
            return e.door() >= 1;
        }, 60);
        QCOMPARE(notched, (QList<int>{1, 2, 3, 4}));
        QVERIFY(slowWinding);
    }

    // The all-relay car: a stepping switch on the controller in place of a
    // selector machine, and a relay for everything else. The MG set starts
    // wye then delta before the generator is ready; the stepper notches a
    // floor at a time, each notch made as the car-top switch meets that
    // floor's notching vane, and picks up each floor relay in turn; the stop
    // relay of the floor with the call picks up the stopping relay; the
    // slowdown step relays drop the five accelerating contactors in reverse
    // order; and the landing's lantern lights through its own relay.
    void relaysDoTheSelectorsWork() {
        Group g;
        g.configure(3, 1);
        Elevator &e = g.car(0);
        const int top = g.profile().floors - 1;
        const double H = g.profile().floorHeight;
        for (Elevator::Role role : {Elevator::PH, Elevator::MGY, Elevator::MGD, Elevator::RUN, Elevator::BKX,
                                    Elevator::HS, Elevator::A4, Elevator::A5, Elevator::UV, Elevator::DV,
                                    Elevator::SNU, Elevator::SND, Elevator::UTR, Elevator::DTR, Elevator::HR,
                                    Elevator::SV1, Elevator::SV4, Elevator::CA, Elevator::CB, Elevator::UTS,
                                    Elevator::DTS, Elevator::DZ, Elevator::DOL, Elevator::PE, Elevator::LU,
                                    Elevator::RL})
            QVERIFY(e.has(role));
        QVERIFY(!e.has(Elevator::AM));
        // As the README counts them: 118 at 12 floors, and 166 at 20.
        QCOMPARE(int(e.bank().relays().size()), 118);
        {
            Group twenty;
            twenty.configure(3, 1);
            twenty.setFloors(20);
            QCOMPARE(int(twenty.car(0).bank().relays().size()), 166);
        }
        // Far more relays than any machine with a selector.
        for (int other = 0; other < 3; ++other) {
            Group o;
            o.configure(other, 1);
            o.setFloors(g.profile().floors);
            QVERIFY(e.bank().relays().size() > 2 * o.car(0).bank().relays().size());
        }
        QVERIFY(e.stopRelay(0, -1) < 0 && e.stopRelay(top, 1) < 0);
        QVERIFY(e.lanternRelay(0, -1) < 0 && e.lanternRelay(top, 1) < 0);
        // Standing at the bottom landing, its terminal slowdown switch is
        // open and its reset switch made, with the stepper home.
        QVERIFY(e.picked(Elevator::PH) && e.picked(Elevator::UTS) && !e.picked(Elevator::DTS) && e.picked(Elevator::DZ));
        QVERIFY(e.picked(Elevator::DTR) && !e.picked(Elevator::UTR) && !e.picked(Elevator::HR));
        QCOMPARE(e.advancerFloor(), 0);

        g.registerHallCall(5, 1);
        QList<int> floors;
        QList<double> notches;
        QStringList order;
        bool wyeFirst = false, lanternLit = false;
        runUntil(g, [&] {
            for (const auto &event : g.takeEvents()) {
                if (event.bank != 1)
                    continue;
                const auto &relay = e.bank().relays()[event.relay];
                const std::string &n = relay.name;
                if (event.picked && relay.group == Floors && n.size() > 2 && n.substr(n.size() - 2) == "FL")
                    floors << relay.floor;
                if (event.picked && n == "GR")
                    wyeFirst = e.picked(Elevator::MGD);
                if (event.picked && n == "SNU")
                    notches << e.position();
                if (!event.picked && (n == "1A" || n == "2A" || n == "3A" || n == "4A" || n == "5A"))
                    order << QString::fromStdString(n);
                if (event.picked && n == "6UL")
                    lanternLit = true;
            }
            return e.door() >= 1;
        }, 60);
        QVERIFY(wyeFirst);
        QCOMPARE(floors, (QList<int>{1, 2, 3, 4, 5}));
        // One notch a floor, each as the switch met that floor's vane.
        QCOMPARE(notches.size(), 5);
        for (int k = 0; k < notches.size(); ++k) {
            const double out = (k + 1) * H - notches[k];
            QVERIFY2(out < e.slowdownDistance() + e.notchingLead() && out > e.slowdownDistance() - e.notchingTail(),
                     qPrintable(QString("notch %1 at %2 m from its landing").arg(k + 1).arg(out)));
        }
        QCOMPARE(order, (QStringList{"5A", "4A", "3A", "2A", "1A"}));
        QVERIFY(lanternLit);
        QCOMPARE(e.nearestFloor(), 5);
        QCOMPARE(e.indicatorFloor(), 5);
        QCOMPARE(e.stepperError(), 0);
        QVERIFY(!e.brokenDown() && !e.picked(Elevator::UTR) && !e.picked(Elevator::DTR));
    }

    // Every notching vane is alike, so nothing tells the controller its
    // stepper is out of step. A hand pulling in the up magnet at a landing
    // puts the stepper a landing ahead of the car, and nothing puts it right
    // there: the car stops a landing short of its call, answering it there,
    // with the indicator showing the landing above. Sent to the bottom
    // landing, it is stopped there by the terminal slowdown switch, though
    // the stepper says it is a landing up, and the reset switch drives the
    // stepper home before the car answers the call.
    void stepperOutOfStepGoesUnnoticed() {
        Group g;
        g.configure(3, 1);
        Elevator &e = g.car(0);
        e.registerCarCall(3);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QVERIFY(runUntil(g, [&] { return e.door() <= 0 && e.preference() == 0; }, 30));
        e.bank().force(e.role(Elevator::SNU), 1);
        QVERIFY(runUntil(g, [&] { return e.advancerFloor() == 4; }, 0.2));
        e.bank().force(e.role(Elevator::SNU), 0);
        runUntil(g, [] { return false; }, 2);
        QCOMPARE(e.advancerFloor(), 4);
        QCOMPARE(e.indicatorFloor(), 4);
        QCOMPARE(e.nearestFloor(), 3);
        QCOMPARE(e.stepperError(), 1);
        QVERIFY(e.brokenDown());
        QCOMPARE(e.reportedFloor(), 4);

        e.registerCarCall(6);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 5);
        QCOMPARE(e.indicatorFloor(), 6);
        QVERIFY(!e.carCall(6));
        QCOMPARE(e.stepperError(), 1);
        QVERIFY(runUntil(g, [&] { return e.door() <= 0; }, 30));

        e.registerCarCall(0);
        bool reset = false;
        QVERIFY(runUntil(g, [&] {
            reset = reset || (e.stepperResetting() && e.nearestFloor() == 0 && e.advancerFloor() == 1);
            return e.door() >= 1;
        }, 90));
        QVERIFY(reset);
        QCOMPARE(e.nearestFloor(), 0);
        QCOMPARE(e.indicatorFloor(), 0);
        QCOMPARE(e.stepperError(), 0);
        QVERIFY(!e.brokenDown());
    }

    // A worn pawl slips a tooth: the stepper misses its notch for the second
    // landing and falls a landing behind the car, which goes a landing past
    // its call, until the mechanic sets the stepper by hand. Notched twice,
    // the stepper gets a landing ahead and the car stops a landing short of
    // the top, taking itself for there, until a run down to the bottom
    // landing resets it.
    void slippingStepperMissesItsLanding() {
        {
            Group g;
            g.configure(3, 1);
            Elevator &e = g.car(0);
            e.fail(Elevator::Fault::StepperSlip);
            e.registerCarCall(4);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
            QCOMPARE(e.nearestFloor(), 5);
            QCOMPARE(e.indicatorFloor(), 4);
            QCOMPARE(e.stepperError(), -1);
            QVERIFY(e.brokenDown());
            QVERIFY(e.repair(Elevator::Fault::StepperSlip));
            QCOMPARE(e.indicatorFloor(), 5);
            QCOMPARE(e.stepperError(), 0);
            QVERIFY(!e.brokenDown());
            QVERIFY(!e.repair(Elevator::Fault::StepperSlip));
        }
        {
            Group g;
            g.configure(3, 1);
            Elevator &e = g.car(0);
            const int top = g.profile().floors - 1;
            e.fail(Elevator::Fault::StepperSlip, 1);
            e.registerCarCall(top);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 90));
            QCOMPARE(e.nearestFloor(), top - 1);
            QCOMPARE(e.indicatorFloor(), top);
            QVERIFY(!e.stepperResetting());
            QVERIFY(runUntil(g, [&] { return e.door() <= 0; }, 30));
            e.registerCarCall(0);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 90));
            QCOMPARE(e.nearestFloor(), 0);
            QCOMPARE(e.indicatorFloor(), 0);
            QCOMPARE(e.stepperError(), 0);
        }
    }

    // With its notching switch's relay wedged out, the stepper can't notch
    // going up and the car passes its call: the terminal slowdown switch
    // stops it at the top landing, the reset switch there drives the
    // stepper up to it, and the car comes back down for the call.
    void stepperIsResetAtTheTop() {
        Group g;
        g.configure(3, 1);
        Elevator &e = g.car(0);
        const int top = g.profile().floors - 1;
        e.bank().force(e.role(Elevator::UV), -1);
        e.registerCarCall(5);
        bool atTheTop = false;
        QVERIFY(runUntil(g, [&] {
            atTheTop = atTheTop || (e.nearestFloor() == top && e.direction() == 0 && e.advancerFloor() == top);
            return e.door() >= 1;
        }, 120));
        QVERIFY(atTheTop);
        QCOMPARE(e.nearestFloor(), 5);
        QCOMPARE(e.indicatorFloor(), 5);
    }

    // Moved on inspection, the car can't trust its stepper: back in service,
    // its homing relay takes it down to the bottom landing, answering
    // nothing on the way and out of the group's service, to have the stepper
    // reset; then it answers its calls. Left standing between landings with
    // nowhere to go, it does the same.
    void carHomesToResetItsStepper() {
        Group g;
        g.configure(3, 2);
        Elevator &e = g.car(0);
        const double H = g.profile().floorHeight;
        e.registerCarCall(4);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QVERIFY(runUntil(g, [&] { return e.door() <= 0 && e.preference() == 0; }, 30));
        e.setInspection(true);
        e.setInspectionRun(1);
        QVERIFY(runUntil(g, [&] { return e.position() > 4 * H + 1.5; }, 30));
        e.setInspectionRun(0);
        QVERIFY(runUntil(g, [&] { return e.direction() == 0; }, 5));
        e.setInspection(false);
        QVERIFY(runUntil(g, [&] { return e.homing(); }, 2));
        QVERIFY(!e.inService());
        e.registerCarCall(2);
        g.registerHallCall(3, -1);
        bool started = false, stopped = false;
        QVERIFY(runUntil(g, [&] {
            started = started || e.direction() != 0;
            stopped = stopped || (started && e.direction() == 0 && e.nearestFloor() > 0);
            return e.nearestFloor() == 0 && e.direction() == 0 && !e.homing();
        }, 90));
        QVERIFY(started && !stopped);
        QCOMPARE(e.advancerFloor(), 0);
        QVERIFY(e.carCall(2));
        QVERIFY(runUntil(g, [&] { return e.nearestFloor() == 2 && e.door() >= 1; }, 60));
        QCOMPARE(e.indicatorFloor(), 2);
        QVERIFY(runUntil(g, [&] { return !g.hallDown(3); }, 120));

        // Stopped between landings with no call, then left alone.
        e.registerCarCall(6);
        QVERIFY(runUntil(g, [&] { return e.position() > 5 * H && e.normalRun(); }, 60));
        e.setStopSwitch(false);
        QVERIFY(runUntil(g, [&] { return e.direction() == 0 && std::abs(e.carSpeed()) < 0.001; }, 10));
        e.setStopSwitch(true);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 6);
        QCOMPARE(e.indicatorFloor(), 6);
    }

    // A car adjusted to slow down over more than a floor still stops at the
    // next floor up: the stepper notches past the vanes already behind the
    // car as it starts, and takes up the stop on its way past.
    void stepperCatchesUpOnAShortRun() {
        Group g;
        g.configure(3, 1);
        g.setRatedSpeed(g.profile().maxSpeed);
        Elevator &e = g.car(0);
        const double H = g.profile().floorHeight;
        runUntil(g, [] { return false; }, 0.1);
        QVERIFY(e.slowdownDistance() + e.notchingLead() > H);
        for (int target : {1, 3, 2}) {
            e.registerCarCall(target);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
            QCOMPARE(e.nearestFloor(), target);
            QVERIFY(std::abs(e.position() - target * H) < e.atFloorTolerance());
            QCOMPARE(e.indicatorFloor(), target);
            runUntil(g, [&] { return e.door() <= 0; }, 30);
        }
    }

    // A hand on a floor's stop relay: held in, the car stops at that floor
    // with no call there; wedged out, it runs by a call there, and answers
    // it once the hand is off.
    void handOnAStopRelay() {
        {
            Group g;
            g.configure(3, 1);
            Elevator &e = g.car(0);
            e.bank().force(e.stopRelay(3, 1), 1);
            e.registerCarCall(7);
            QVERIFY(runUntil(g, [&] { return e.direction() == 0 && e.position() > 1; }, 60));
            QCOMPARE(e.nearestFloor(), 3);
        }
        {
            Group g;
            g.configure(3, 1);
            Elevator &e = g.car(0);
            const double H = g.profile().floorHeight;
            e.bank().force(e.stopRelay(3, 1), -1);
            g.registerHallCall(3, 1);
            e.registerCarCall(7);
            bool ranBy = false;
            QVERIFY(runUntil(g, [&] {
                ranBy = ranBy || (e.position() > 3.5 * H && g.hallUp(3));
                return e.nearestFloor() == 7 && e.door() >= 1;
            }, 90));
            QVERIFY(ranBy);
            e.bank().release();
            QVERIFY(runUntil(g, [&] { return !g.hallUp(3); }, 120));
        }
    }

    // Going up, the car stops for an up call on the way and passes a down
    // call, then answers the down call on the way back.
    void selectiveCollective() {
        Group g;
        Elevator &e = g.car(0);
        e.registerCarCall(7);
        g.registerHallCall(3, -1);
        g.registerHallCall(5, 1);
        QList<int> stops;
        double lastStop = -100;
        runUntil(g, [&] {
            if (e.door() >= 1 && g.time() - lastStop > 8) {
                stops << e.nearestFloor();
                lastStop = g.time();
            }
            return stops.size() == 3;
        }, 180);
        QCOMPARE(stops, (QList<int>{5, 7, 3}));
    }

    // A car too full for anyone else turns the people at the landing away;
    // they wait for the next car without pressing the button again while it
    // stands there, so its doors close and it leaves rather than reopening
    // for them over and over.
    void fullCarClosesItsDoorsAndLeaves() {
        for (int profile : {0, 2, 3}) {
            Group g;
            g.configure(profile, 1);
            g.setPassengers(true);
            Elevator &e = g.car(0);
            e.setExtraLoad(g.profile().capacity * 1.08);
            QVERIFY(!e.roomAboard());
            g.registerHallCall(0, 1);
            e.registerCarCall(3);
            int openings = 0;
            bool wasOpen = false;
            const bool left = runUntil(g, [&] {
                const bool open = e.door() > 0;
                if (open && !wasOpen && e.nearestFloor() == 0)
                    ++openings;
                wasOpen = open;
                return e.position() > g.profile().floorHeight;
            }, 60);
            QVERIFY2(left, qPrintable(QString("%1: still at the lobby, doors opened %2 times").arg(QString::fromStdString(g.profile().id)).arg(openings)));
            QVERIFY2(openings <= 2, qPrintable(QString::number(openings)));
        }

        // Your own presses of the hall button still reopen the doors, as they
        // did on the real cars; once you stop, the full car closes up and goes.
        Group g;
        g.configure(0, 1);
        g.setPassengers(true);
        Elevator &e = g.car(0);
        e.setExtraLoad(g.profile().capacity * 1.08);
        for (int i = 0; i < 40; ++i) {
            g.registerHallCall(0, 1);
            g.advance(0.5);
        }
        e.registerCarCall(3);
        QVERIFY(runUntil(g, [&] { return e.position() > g.profile().floorHeight; }, 60));
    }

    // Worn brake linings let the car slide past the sill as the brake sets
    // late, and a heavy car creep against them standing; worn gearing lets
    // the car settle off the sill once the brake holds it. Either way the
    // car is left off the floor, and on the machines that relevel, the
    // releveling relay brings it back.
    void wearLeavesTheCarOffTheFloorAndItRelevels() {
        struct Case { const char *what; double brake, wear, load; };
        for (const Case c : {Case{"brake", 1.0, 0.0, 1.0}, Case{"gearing", 0.0, 1.0, 0.0}}) {
            for (int profile : {0, 1, 3}) {
                Group g;
                g.configure(profile, 1);
                Elevator &e = g.car(0);
                const double H = g.profile().floorHeight;
                e.setBrakeWear(c.brake);
                e.setWear(c.wear);
                e.setExtraLoad(c.load * g.profile().capacity);
                e.registerCarCall(3);
                double worst = 0;
                bool releveled = false;
                QVERIFY(runUntil(g, [&] {
                    if (e.direction() == 0 && std::abs(e.speed()) < 1e-6 && e.nearestFloor() == 3)
                        worst = std::max(worst, std::abs(e.position() - 3 * H));
                    releveled = releveled || e.picked(Elevator::RL);
                    return e.door() >= 1;
                }, 60));
                // Releveling keeps it near the sill from then on.
                double after = 0;
                runUntil(g, [&] {
                    releveled = releveled || e.picked(Elevator::RL);
                    after = std::max(after, std::abs(e.position() - 3 * H));
                    return false;
                }, 20);
                QVERIFY2(std::max(worst, after) > 0.010, qPrintable(QString("%1 on %2: worst %3 mm").arg(c.what).arg(profile).arg(std::max(worst, after) * 1000)));
                QVERIFY2(releveled, qPrintable(QString("%1 on %2").arg(c.what).arg(profile)));
                QVERIFY2(after < 0.025, qPrintable(QString("%1 on %2: %3 mm off").arg(c.what).arg(profile).arg(after * 1000)));
            }
        }
    }

    // A car that runs past its floor while leveling (here a hard
    // deceleration on worn gear, with a worn brake) stops, comes back, and
    // opens there, rather than carrying on to the next call.
    void overshootReturnsToItsFloor() {
        for (int profile : {0, 3})
        for (int from : {0, 7}) {
            Group g;
            g.configure(profile, 1);
            g.setRide({MaxRate, MaxRate, MaxJerk});
            Elevator &e = g.car(0);
            const double H = g.profile().floorHeight;
            if (from) {
                e.registerCarCall(from);
                QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 120));
                QVERIFY(runUntil(g, [&] { return e.door() <= 0; }, 30));
                e.setExtraLoad(g.profile().capacity);
            }
            e.setBrakeWear(1);
            e.setWear(1);
            const int dir = from ? -1 : 1;
            e.registerCarCall(3);
            e.registerCarCall(from ? 0 : 7);
            double past = 0;
            QVERIFY(runUntil(g, [&] { past = std::max(past, dir * (e.position() - 3 * H)); return e.door() >= 1; }, 120));
            QVERIFY2(past > 2 * e.atFloorTolerance(), qPrintable(QString("only %1 m past").arg(past)));
            QCOMPARE(e.nearestFloor(), 3);
            QVERIFY(std::abs(e.position() - 3 * H) < e.atFloorTolerance());
            QVERIFY(!e.carCall(3));
            QVERIFY(e.carCall(from ? 0 : 7));
        }
    }

    // With two cars, a hall call brings one car, not both: a car passing
    // a call stops for it only if the other car isn't already stopping
    // there for it, and a car the call is taken from drops it. Over twenty
    // minutes of random hall calls, hardly a stop is made for a call the
    // other car has just answered (the odd one is a car whose plans changed
    // after it set off).
    void twoCarsDontAnswerTheSameCall() {
        for (int profile : {0, 1, 2, 3}) {
            std::mt19937 random(5);
            auto between = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(random); };
            Group g;
            g.configure(profile, 2);
            g.setPassengers(false);
            const double H = g.profile().floorHeight;
            const int floors = g.profile().floors;
            double nextCall = 0, lastAnswer[MaxFloors];
            int answerer[MaxFloors];
            std::fill(lastAnswer, lastAnswer + MaxFloors, -100);
            std::fill(answerer, answerer + MaxFloors, -1);
            bool hall[MaxFloors][2] = {};
            int lastDir[2] = {0, 0}, landFloor[2] = {-1, -1};
            bool home[2] = {}, opened[2] = {};
            double landed[2] = {-1, -1};
            int wasted = 0, stops = 0, answered = 0;
            runUntil(g, [&] {
                if (g.time() > nextCall) {
                    nextCall = g.time() + between(3, 15);
                    const int f = int(between(0, floors));
                    g.registerHallCall(f, f == floors - 1 ? -1 : f == 0 ? 1 : (between(0, 1) < 0.5 ? 1 : -1));
                }
                for (int f = 0; f < floors; ++f)
                    for (int k = 0; k < 2; ++k) {
                        const bool now = g.hallCall(f, k == 0 ? 1 : -1);
                        if (hall[f][k] && !now) {
                            ++answered;
                            lastAnswer[f] = g.time();
                            for (int c = 0; c < 2; ++c)
                                if (g.car(c).direction() == 0 && std::abs(g.car(c).position() - f * H) < 0.1)
                                    answerer[f] = c;
                        }
                        hall[f][k] = now;
                    }
                for (int c = 0; c < 2; ++c) {
                    Elevator &e = g.car(c);
                    // A car going home to the lobby isn't answering anything.
                    if (e.direction() != 0)
                        home[c] = e.homeCall();
                    if (lastDir[c] != 0 && e.direction() == 0 && home[c])
                        home[c] = false;
                    else if (lastDir[c] != 0 && e.direction() == 0 && std::abs(e.position() - e.nearestFloor() * H) < 0.1) {
                        landed[c] = g.time();
                        landFloor[c] = e.nearestFloor();
                        opened[c] = false;
                        ++stops;
                    }
                    lastDir[c] = e.direction();
                    if (landed[c] >= 0 && e.door() > 0)
                        opened[c] = true;
                    if (landed[c] >= 0 && g.time() - landed[c] > 3) {
                        const int f = landFloor[c];
                        // Stopped, doors shut, at a floor the other car
                        // answered a call at moments before or after.
                        if (std::abs(lastAnswer[f] - landed[c]) < 15 && answerer[f] != c && !opened[c])
                            ++wasted;
                        landed[c] = -1;
                    }
                }
                return false;
            }, 1200);
            QVERIFY2(answered > 60, qPrintable(QString("only %1 calls answered").arg(answered)));
            QVERIFY2(wasted * 25 <= stops, qPrintable(QString("profile %1: %2 of %3 stops were for a call the other car took").arg(profile).arg(wasted).arg(stops)));
        }
    }

    // However the Otis or the all-relay car is set up and worn (its speed,
    // ride, load, brake, gearing and ropes all at random), a car that comes
    // to rest off a floor where a car call waits answers it there before
    // going anywhere else; and it never runs through a floor it owed a stop.
    void neverSkipsAFloorWhenMisleveled() {
        std::mt19937 random(11);
        auto between = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(random); };
        QStringList bad;
        for (int trial = 0; trial < 60; ++trial) {
            Group g;
            g.configure(trial < 30 ? 0 : 3, 1);
            Elevator &e = g.car(0);
            const double H = g.profile().floorHeight;
            g.setRatedSpeed(between(g.profile().minSpeed, g.profile().maxSpeed));
            g.setRide({between(MinRate, MaxRate), between(MinRate, MaxRate), between(MinJerk, MaxJerk)});
            e.setExtraLoad(between(0, 1.1) * g.profile().capacity);
            e.setBrakeWear(between(0, 1));
            e.setWear(between(0, 1));
            e.setRopeWear(between(0, 1));
            g.setPassengers(trial % 2 == 1);
            g.advance(2);
            double last = e.position(), nextCall = 0;
            int owed[8] = {}, lastDir = 0, restFloor = -1;
            runUntil(g, [&] {
                if (g.time() > nextCall) {
                    nextCall = g.time() + between(2, 12);
                    const int f = int(between(0, 8)), kind = int(between(0, 3));
                    if (kind == 0)
                        e.registerCarCall(f);
                    else
                        g.registerHallCall(f, kind == 1 ? (f < 7 ? 1 : -1) : (f > 0 ? -1 : 1));
                }
                const int d = e.direction();
                if (d != lastDir)
                    std::fill(owed, owed + 8, 0);
                lastDir = d;
                for (int f = 0; f < 8; ++f) {
                    const double slowdown = f * H - d * e.slowdownDistance();
                    if (d != 0 && e.normalRun() && (last - slowdown) * (e.position() - slowdown) <= 0 && last != e.position())
                        owed[f] = (e.carCall(f) ? 1 : 0) | (g.hallCall(f, d) ? 2 : 0);
                    const double sill = f * H;
                    if (d != 0 && std::abs(e.speed()) > 0.3 && (last - sill) * (e.position() - sill) < 0) {
                        if (((owed[f] & 1) && e.carCall(f)) || ((owed[f] & 2) && g.hallCall(f, d)))
                            bad << QString("trial %1 ran through floor %2 at %3 s").arg(trial).arg(f).arg(g.time());
                        owed[f] = 0;
                    }
                }
                if (e.stepperError() != 0)
                    bad << QString("trial %1 stepper %2 out at %3 s").arg(trial).arg(e.stepperError()).arg(g.time());
                last = e.position();
                if (d == 0 && std::abs(e.speed()) < 1e-3 && e.door() <= 0) {
                    const int f = e.nearestFloor();
                    const double off = std::abs(e.position() - f * H);
                    if (off > e.atFloorTolerance() && off < 0.6 * H && e.carCall(f))
                        restFloor = f;
                }
                if (restFloor >= 0 && e.door() >= 1) {
                    if (e.nearestFloor() != restFloor && e.carCall(restFloor))
                        bad << QString("trial %1 stood off floor %2, then opened at %3 at %4 s").arg(trial).arg(restFloor).arg(e.nearestFloor()).arg(g.time());
                    restFloor = -1;
                }
                return !bad.isEmpty() || e.fusesBlown() || e.governorTripped() || e.overloadTripped() || g.time() > 400;
            }, 500);
        }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join("; ")));
    }

    // Every machine stops level, and never trips anything, with its
    // acceleration, deceleration and jerk anywhere in their ranges, on short
    // runs and long ones, up and down.
    void rideSettingsStopLevel() {
        QStringList bad;
        for (int profile = 0; profile < 4; ++profile)
            for (int corner = 0; corner < 8; ++corner) {
                const Ride ride{corner & 1 ? MaxRate : MinRate, corner & 2 ? MaxRate : MinRate, corner & 4 ? MaxJerk : MinJerk};
                Group g;
                g.configure(profile, 1);
                g.setRide(ride);
                Elevator &e = g.car(0);
                const double H = g.profile().floorHeight;
                g.advance(1);
                for (int target : {1, 4, 3, 0}) {
                    e.registerCarCall(target);
                    const bool ok = runUntil(g, [&] { return e.door() >= 1; }, 120);
                    const double error = e.position() - target * H;
                    if (!ok || std::abs(error) > e.atFloorTolerance() || e.governorTripped() || e.overloadTripped())
                        bad << QString("%1 %2/%3/%4 to %5: %6 mm").arg(QString::fromStdString(g.profile().id)).arg(ride.acceleration).arg(ride.deceleration).arg(ride.jerk).arg(target).arg(error * 1000, 0, 'f', 0);
                    runUntil(g, [&] { return e.door() <= 0; }, 30);
                }
            }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join("; ")));
    }

    // The pattern drive follows its settings: the acceleration the car
    // reaches is the one set; and a run of one floor, which the pattern
    // begins already within the slowdown distance, still gets well above
    // leveling speed before it turns over onto the slowdown curve.
    void patternFollowsTheRideSettings() {
        for (double rate : {0.5, 1.0, 1.4}) {
            Group g;
            g.configure(1, 1);
            g.setRide({rate, 1.0, 2.0});
            Elevator &e = g.car(0);
            g.advance(1);
            e.registerCarCall(5);
            double peak = 0;
            QVERIFY(runUntil(g, [&] { peak = std::max(peak, e.acceleration()); return e.door() >= 1; }, 60));
            QVERIFY2(std::abs(peak - rate) < 0.1 * rate, qPrintable(QString("%1 set, %2 reached").arg(rate).arg(peak)));
        }
        Group g;
        g.configure(1, 1);
        Elevator &e = g.car(0);
        g.advance(1);
        e.registerCarCall(1);
        double fastest = 0;
        QVERIFY(runUntil(g, [&] { fastest = std::max(fastest, e.speed()); return e.door() >= 1; }, 30));
        QVERIFY2(fastest > 0.4 * e.ratedSpeed(), qPrintable(QString("%1 m/s").arg(fastest)));
        QVERIFY(std::abs(e.position() - g.profile().floorHeight) < e.atFloorTolerance());
    }

    // A gentler setting takes longer over the same run, on every drive.
    void gentlerRideTakesLonger() {
        for (int profile = 0; profile < 4; ++profile) {
            double took[2];
            for (int k = 0; k < 2; ++k) {
                Group g;
                g.configure(profile, 1);
                g.setRide(k ? Ride{0.4, 0.4, 1.0} : Ride{1.2, 1.2, 3.0});
                Elevator &e = g.car(0);
                g.advance(1);
                const double start = g.time();
                e.registerCarCall(4);
                QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 120));
                took[k] = g.time() - start;
            }
            QVERIFY2(took[1] > took[0] + 1, qPrintable(QString("%1: %2 s, %3 s").arg(QString::fromStdString(profiles()[profile].id)).arg(took[0]).arg(took[1])));
        }
    }

    // A door lock contact that won't make holds the car at the landing with
    // its doors shut; after a few seconds the doors reopen to wipe it, and
    // the mechanic's repair puts it right for good.
    void doorLockFaultRecyclesTheDoors() {
        Group g;
        g.configure(0, 1);
        Elevator &e = g.car(0);
        e.fail(Elevator::Fault::DoorLock);
        e.registerCarCall(3);
        bool reopened = false;
        bool closed = false;
        runUntil(g, [&] {
            closed = closed || e.door() <= 0;
            reopened = reopened || (closed && e.door() > 0.5);
            return reopened;
        }, 30);
        QVERIFY(reopened);
        QVERIFY(e.nearestFloor() == 0 || !e.doorLockFault());
        e.repair();
        QVERIFY(!e.brokenDown());
        QVERIFY(runUntil(g, [&] { return e.nearestFloor() == 3 && e.door() >= 1; }, 60));
    }

    // A burnt-out coil: the relay's coil is energised and its armature stays
    // out. Without the third accelerating contactor the car runs slow; with
    // a car call relay gone its button does nothing; repaired, all is well.
    void burntCoilsShowTheirSymptoms() {
        Group g;
        g.configure(0, 1);
        Elevator &e = g.car(0);
        e.fail(Elevator::Fault::BurntCoil, e.role(Elevator::A3));
        QCOMPARE(e.burntRelays(), std::vector<int>{e.role(Elevator::A3)});
        e.registerCarCall(7);
        double fastest = 0;
        QVERIFY(runUntil(g, [&] {
            fastest = std::max(fastest, std::abs(e.carSpeed()));
            return e.nearestFloor() == 7 && e.door() >= 1;
        }, 90));
        QVERIFY2(fastest < 0.8 * e.ratedSpeed(), qPrintable(QString::number(fastest)));
        QVERIFY(e.bank().coilOn(e.role(Elevator::A3)) || !e.picked(Elevator::A3));

        // A second coil goes, the first still out.
        e.fail(Elevator::Fault::BurntCoil, e.carCallRelay(2));
        QVERIFY(e.bank().relays()[e.role(Elevator::A3)].burnt);
        QCOMPARE(int(e.burntRelays().size()), 2);
        e.registerCarCall(2);
        g.advance(20);
        QVERIFY(!e.carCall(2));
        QCOMPARE(e.nearestFloor(), 7);
        QVERIFY(e.repair());
        QVERIFY(e.burntRelays().empty() && !e.bank().relays()[e.role(Elevator::A3)].burnt);
        QVERIFY(runUntil(g, [&] { return e.nearestFloor() == 2 && e.door() >= 1; }, 60));
    }

    // Faults come on top of each other, and the mechanic can see to each
    // alone: a burnt coil and a dragging brake together, the coil replaced
    // and the brake left; the brake adjusted at the next visit.
    void faultsComeTogether() {
        Group g;
        g.configure(3, 1);
        Elevator &e = g.car(0);
        e.fail(Elevator::Fault::BurntCoil, e.role(Elevator::A4));
        e.fail(Elevator::Fault::BurntCoil, e.role(Elevator::A5));
        e.fail(Elevator::Fault::BrakeDrag);
        e.fail(Elevator::Fault::DoorLock);
        QCOMPARE(int(e.burntRelays().size()), 2);
        QVERIFY(e.brakeDragging() && e.doorLockFault());
        QVERIFY(e.repair(Elevator::Fault::BurntCoil, e.role(Elevator::A4)));
        QVERIFY(!e.repair(Elevator::Fault::BurntCoil, e.role(Elevator::A4)));
        QCOMPARE(e.burntRelays(), std::vector<int>{e.role(Elevator::A5)});
        QVERIFY(e.repair(Elevator::Fault::DoorLock));
        QVERIFY(e.brokenDown());
        e.registerCarCall(5);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 90));
        QCOMPARE(e.nearestFloor(), 5);
        QVERIFY(e.repair());
        QVERIFY(!e.brokenDown() && !e.brakeDragging() && e.burntRelays().empty());
        QVERIFY(!e.repair());
    }

    // A brake that doesn't lift clear drags: lifting a loaded car, the motor
    // works the harder for it, and on a long busy spell the overload trips.
    void draggingBrakeHeatsTheMotor() {
        double current[2] = {0, 0};
        for (int dragging : {0, 1}) {
            Group g;
            g.configure(0, 1);
            Elevator &e = g.car(0);
            e.setExtraLoad(g.profile().capacity);
            if (dragging)
                e.fail(Elevator::Fault::BrakeDrag);
            e.registerCarCall(7);
            double sum = 0;
            int n = 0;
            QVERIFY(runUntil(g, [&] {
                if (std::abs(e.carSpeed()) > 0.9 * e.ratedSpeed()) {
                    sum += e.motorCurrent();
                    ++n;
                }
                return e.nearestFloor() == 7 && e.door() >= 1;
            }, 60));
            current[dragging] = sum / std::max(1, n);
        }
        QVERIFY2(current[1] > current[0] + 0.3, qPrintable(QString("%1 %2").arg(current[0]).arg(current[1])));
    }

    // Breakdowns on a worn machine under traffic: things go wrong, as they
    // did, but nothing worse than the faults themselves. A mechanic who
    // comes every two minutes keeps both cars going.
    void randomBreakdownsUnderTraffic() {
        for (int profile : {0, 1, 2, 3}) {
            Group g;
            g.configure(profile, 2);
            g.setPassengers(true);
            g.setBreakdowns(true);
            for (int c = 0; c < 2; ++c) {
                g.car(c).setWear(1);
                g.car(c).setBrakeWear(0.6);
            }
            int faults = 0;
            int runs = 0;
            bool running[2] = {false, false};
            bool was[2] = {false, false};
            double nextVisit = 120;
            QString trouble;
            runUntil(g, [&] {
                for (int c = 0; c < 2; ++c) {
                    Elevator &e = g.car(c);
                    const bool down = e.brokenDown() || e.fusesBlown() || e.governorTripped();
                    if (down && !was[c])
                        ++faults;
                    was[c] = down;
                    if (e.safetiesSet() && trouble.isEmpty())
                        trouble = QString("car %1 set its safeties at %2 s").arg(c).arg(g.time());
                }
                if (g.time() > nextVisit) {
                    nextVisit += 120;
                    for (int c = 0; c < 2; ++c) {
                        Elevator &e = g.car(c);
                        e.repair();
                        e.replaceFuses();
                        e.resetOverload();
                        e.resetGovernor();
                        // A car left dead creeps; one that crept onto a final
                        // limit is backed well off it on inspection.
                        if (e.finalLimit()) {
                            e.setInspection(true);
                            e.setInspectionRun(e.position() > 1 ? -1 : 1);
                        }
                    }
                }
                const double top = (g.profile().floors - 1) * g.profile().floorHeight;
                for (int c = 0; c < 2; ++c) {
                    Elevator &e = g.car(c);
                    if (e.inspection() && e.position() > 0.3 && e.position() < top - 0.3) {
                        e.setInspectionRun(0);
                        e.setInspection(false);
                    }
                }
                for (int c = 0; c < 2; ++c) {
                    const bool r = g.car(c).normalRun();
                    if (r && !running[c])
                        ++runs;
                    running[c] = r;
                }
                return false;
            }, 3600);
            QVERIFY2(trouble.isEmpty(), qPrintable(trouble));
            QVERIFY2(faults >= 2, qPrintable(QString("%1: %2 faults in an hour").arg(QString::fromStdString(g.profile().id)).arg(faults)));
            // Overhauled and put right, the cars still answer. (A worn brake
            // may well have let an overloaded car slide onto a final limit.)
            g.setBreakdowns(false);
            g.setPassengers(false);
            const double top = (g.profile().floors - 1) * g.profile().floorHeight;
            for (int c = 0; c < 2; ++c) {
                Elevator &e = g.car(c);
                e.setWear(0);
                e.setBrakeWear(0);
                e.repair();
                e.replaceFuses();
                runUntil(g, [&] { return e.resetOverload() || !e.overloadTripped(); }, 200);
                runUntil(g, [&] { return e.resetGovernor() || !e.governorTripped(); }, 30);
                if (e.inspection() || e.finalLimit()) {
                    e.setInspection(true);
                    e.setInspectionRun(e.position() > 1 ? -1 : 1);
                    runUntil(g, [&] { return e.position() > 0.3 && e.position() < top - 0.3; }, 120);
                    e.setInspection(false);
                }
            }
            Elevator &e = g.car(0);
            const int target = e.nearestFloor() == 1 ? 0 : 1;
            e.registerCarCall(target);
            // Riders still aboard have their calls answered first.
            runUntil(g, [&] { return e.nearestFloor() == target && e.door() >= 1; }, 900);
            QVERIFY2(e.nearestFloor() == target,
                     qPrintable(QString("%1: car 0 at %2 m").arg(QString::fromStdString(g.profile().id)).arg(e.position())));
        }
    }

    // Every machine stops level at its sill over the speeds it can be
    // adjusted to, light or loaded, up and down.
    void stopsLevelAtEverySpeed() {
        QStringList bad;
        for (int profile = 0; profile < 4; ++profile) {
            const Profile &p = profiles()[profile];
            for (double v : {p.minSpeed, p.contractSpeed, p.maxSpeed}) {
                for (double share : {0.0, 0.5, 1.0}) {
                    Group g;
                    g.configure(profile, 1);
                    g.setRatedSpeed(v);
                    Elevator &e = g.car(0);
                    e.setExtraLoad(share * p.capacity);
                    for (int target : {3, 1, p.floors - 1, 0}) {
                        e.registerCarCall(target);
                        if (!runUntil(g, [&] { return e.door() >= 1; }, 120)) {
                            bad << QString("%1 %2 m/s %3: never reached %4 (at %5 m, v %6, dir %7, fuses %8, OL %9, gov %10, seek, U%11 D%12 UP%13 DP%14 SAF%15 door %16 BK%17)").arg(QString::fromStdString(p.id)).arg(v).arg(share).arg(target + 1).arg(e.position()).arg(e.speed()).arg(e.direction()).arg(e.fusesBlown()).arg(e.overloadTripped()).arg(e.governorTripped()).arg(e.picked(Elevator::U)).arg(e.picked(Elevator::D)).arg(e.picked(Elevator::UP)).arg(e.picked(Elevator::DP)).arg(e.picked(Elevator::SAF)).arg(e.door()).arg(e.picked(Elevator::BK));
                            break;
                        }
                        // As the doors open, before any relevel.
                        const double error = e.position() - target * p.floorHeight;
                        const double allowed = profile == 2 ? 0.036 : 0.010;
                        if (std::abs(error) > allowed || e.nearestFloor() != target)
                            bad << QString("%1 %2 m/s load %3 floor %4: %5 mm").arg(QString::fromStdString(p.id)).arg(v).arg(share).arg(target + 1).arg(error * 1000, 0, 'f', 1);
                        runUntil(g, [&] { return e.door() <= 0; }, 30);
                    }
                }
            }
        }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join("\n")));
    }

    // Selective-collective operation under random traffic, on every machine,
    // with one car and two: a car never runs through a floor where a call
    // for its direction was registered before it reached that floor's
    // slowdown point (unless the other car is stopping there for it), and
    // no call waits forever.
    void neverMissesACall() {
        for (int profile = 0; profile < 4; ++profile) {
            for (int cars = 1; cars <= 2; ++cars) {
                Group g;
                g.configure(profile, cars);
                const Profile &p = g.profile();
                const double H = p.floorHeight;
                std::mt19937 random(profile * 10 + cars);
                // For each car and floor, the calls it had to stop for when it
                // passed the floor's slowdown point.
                std::vector<std::array<int, MaxFloors>> owed(cars);
                for (auto &o : owed)
                    o.fill(0);
                std::vector<double> last(cars);
                for (int c = 0; c < cars; ++c)
                    last[c] = g.car(c).position();
                std::array<std::array<double, 3>, MaxFloors> since{};
                QStringList misses;
                double nextCall = 1;
                double longest = 0;
                QString worst;
                runUntil(g, [&] {
                    if (g.time() > nextCall) {
                        nextCall = g.time() + 4 + std::uniform_real_distribution<double>(0, 20 / cars)(random);
                        const int f = std::uniform_int_distribution<int>(0, p.floors - 1)(random);
                        switch (std::uniform_int_distribution<int>(0, 2)(random)) {
                        case 0: g.car(std::uniform_int_distribution<int>(0, cars - 1)(random)).registerCarCall(f); break;
                        case 1: g.registerHallCall(f, 1); break;
                        default: g.registerHallCall(f, -1); break;
                        }
                    }
                    for (int c = 0; c < cars; ++c) {
                        const Elevator &e = g.car(c);
                        const int d = e.direction();
                        const double now = e.position();
                        for (int f = 0; f < p.floors; ++f) {
                            const double slowdown = f * H - d * e.slowdownDistance();
                            if (d != 0 && e.normalRun() && (last[c] - slowdown) * (now - slowdown) <= 0 && last[c] != now)
                                owed[c][f] = (e.carCall(f) ? 1 : 0) | (g.hallCall(f, d) ? 2 : 0);
                            const double sill = f * H;
                            if (d != 0 && std::abs(e.speed()) > 0.3 && (last[c] - sill) * (now - sill) < 0) {
                                const bool car = (owed[c][f] & 1) && e.carCall(f);
                                // A hall call the other car is stopping for is its.
                                const bool hall = (owed[c][f] & 2) && g.hallCall(f, d) && !g.answeredByOther(c, f, d);
                                if (car || hall)
                                    misses << QString("%1 car %2 ran %3 floor %4 at %5 s").arg(QString::fromStdString(p.id)).arg(c).arg(d > 0 ? "up through" : "down through").arg(f + 1).arg(g.time(), 0, 'f', 1);
                                owed[c][f] = 0;
                            }
                        }
                        // With nothing failing, the stepper never loses its place.
                        if (e.stepperError() != 0 && misses.size() < 5)
                            misses << QString("%1 car %2 stepper %3 out at %4 s").arg(QString::fromStdString(p.id)).arg(c).arg(e.stepperError()).arg(g.time(), 0, 'f', 1);
                        last[c] = now;
                    }
                    // How long any call has waited.
                    for (int f = 0; f < p.floors; ++f) {
                        bool on[3] = {g.hallUp(f), g.hallDown(f), false};
                        for (int c = 0; c < cars; ++c)
                            on[2] = on[2] || g.car(c).carCall(f);
                        for (int k = 0; k < 3; ++k) {
                            since[f][k] = on[k] ? (since[f][k] == 0 ? g.time() : since[f][k]) : 0;
                            if (on[k] && g.time() - since[f][k] > longest) {
                                longest = g.time() - since[f][k];
                                worst = QString("floor %1 %2 from %3 s").arg(f + 1).arg(k == 0 ? "up" : k == 1 ? "down" : "car").arg(since[f][k], 0, 'f', 1);
                            }
                        }
                    }
                    return false;
                }, 900);
                QVERIFY2(misses.isEmpty(), qPrintable(misses.join("; ")));
                // A single car takes longer to come round a taller building.
                const double patience = std::max(150.0, 20.0 * (p.floors - 2));
                QVERIFY2(longest < patience, qPrintable(QString("%1 %2 cars: a call waited %3 s, %4").arg(QString::fromStdString(p.id)).arg(cars).arg(longest).arg(worst)));
            }
        }
    }

    // A call registered after the car has passed that floor's slowdown point
    // finds the advancer already gone on, so the car runs by.
    void lateCallIsPassed() {
        Group g;
        Elevator &e = g.car(0);
        e.registerCarCall(6);
        const double H = g.profile().floorHeight;
        QVERIFY(runUntil(g, [&] { return e.position() > 3 * H - g.profile().slowdownDistance + 0.3; }, 30));
        QCOMPARE(e.advancerFloor(), 4);
        e.registerCarCall(3);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 6);
        QVERIFY(e.carCall(3));
    }

    void doorsMustBeLockedToRun() {
        Group g;
        Elevator &e = g.car(0);
        e.registerCarCall(4);
        e.pressDoorOpen();
        bool ranOpen = false;
        runUntil(g, [&] {
            ranOpen |= e.normalRun() && e.door() > 0;
            return e.nearestFloor() == 4 && e.door() >= 1;
        }, 60);
        QVERIFY(!ranOpen);
        QCOMPARE(e.nearestFloor(), 4);
    }

    void stopSwitchSetsTheBrake() {
        Group g;
        Elevator &e = g.car(0);
        e.registerCarCall(7);
        QVERIFY(runUntil(g, [&] { return e.speed() > 1.5; }, 30));
        e.setStopSwitch(false);
        QVERIFY(runUntil(g, [&] { return e.speed() == 0; }, 5));
        QVERIFY(!e.picked(Elevator::SAF));
        QVERIFY(!e.picked(Elevator::BK));
        e.setStopSwitch(true);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 7);
    }

    void callAtTheCarsFloorOpensTheDoors() {
        Group g;
        g.registerHallCall(0, 1);
        QVERIFY(runUntil(g, [&] { return g.car(0).door() >= 1; }, 10));
        QCOMPARE(g.car(0).lantern(), 1);
        QVERIFY(!g.hallUp(0));
    }

    void restsWhenIdle() {
        Group g;
        QVERIFY(g.quiescent());
        g.car(0).registerCarCall(1);
        QVERIFY(!g.quiescent());
        QVERIFY(runUntil(g, [&] { return g.quiescent(); }, 120));
        QVERIFY(!g.car(0).picked(Elevator::MG));
        QCOMPARE(g.car(0).nearestFloor(), 1);
    }

    // Ropes stretch more with more of them paid out and more load on them.
    void ropesStretchWithLoadAndLength() {
        Group g;
        Elevator &e = g.car(0);
        runUntil(g, [] { return false; }, 2);
        const double empty = e.stretch();
        e.setExtraLoad(1000);
        runUntil(g, [] { return false; }, 6);
        QVERIFY(e.stretch() > empty + 0.005);
        e.setRopeWear(1.0);
        runUntil(g, [] { return false; }, 6);
        QVERIFY(e.stretch() > empty + 0.02);
    }

    // People stepping in stretch the ropes; with doors open, the car sinks
    // below the sill and the releveling relay brings it back.
    void loadingRelevels() {
        Group g;
        Elevator &e = g.car(0);
        e.setRopeWear(0.8);
        e.pressDoorOpen();
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 10));
        e.setExtraLoad(1200);
        bool releveled = false;
        QVERIFY(runUntil(g, [&] {
            releveled |= e.picked(Elevator::RL) && e.picked(Elevator::U);
            return releveled && !e.picked(Elevator::RL) && std::abs(e.speed()) < 1e-4;
        }, 20));
        QVERIFY2(std::abs(e.position()) < 0.008, qPrintable(QString::number(e.position())));
    }

    // The two-speed AC car has no releveling: where it stops depends on its
    // load, and it stays there.
    void acStopDependsOnLoad() {
        double stops[2];
        for (int i = 0; i < 2; ++i) {
            Group g;
            g.configure(2, 1);
            Elevator &e = g.car(0);
            e.setExtraLoad(i == 0 ? 0 : 1100);
            e.registerCarCall(3);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
            stops[i] = e.position() - 3 * g.profile().floorHeight;
        }
        QVERIFY2(stops[0] - stops[1] > 0.02, qPrintable(QString("%1 %2").arg(stops[0]).arg(stops[1])));
    }

    // A worn two-speed car settles a few centimetres past a terminal landing
    // as its backlash is taken up (an empty car above the top, a full one
    // below the bottom), still level enough to open there. Called away, it
    // leaves: the cams must not take the landing it stands at for the next
    // stop, and stop it before the brake lifts, over and over.
    void acLeavesATerminalItSettledPast() {
        for (const bool top : {true, false}) {
            Group g;
            g.configure(2, 1);
            g.setRatedSpeed(g.profile().maxSpeed);
            Elevator &e = g.car(0);
            const double H = g.profile().floorHeight;
            const int last = g.profile().floors - 1;
            const int terminal = top ? last : 0;
            e.setWear(0.6);
            e.setExtraLoad(top ? 0 : 1100);
            e.registerCarCall(top ? last : 2);
            QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
            if (!top) {
                QVERIFY(runUntil(g, [&] { return e.door() <= 0; }, 30));
                e.registerCarCall(0);
                QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
            }
            QVERIFY(runUntil(g, [&] { return e.door() <= 0 && std::abs(e.speed()) < 1e-6; }, 30));
            g.advance(2);
            const double past = (top ? 1 : -1) * (e.position() - terminal * H);
            QVERIFY2(past > 0.02 && past < e.atFloorTolerance(), qPrintable(QString("%1 m past").arg(past)));
            e.registerCarCall(top ? 1 : last - 1);
            QVERIFY2(runUntil(g, [&] { return std::abs(e.position() - terminal * H) > H; }, 20),
                     qPrintable(QString("still at %1 m").arg(e.position())));
        }
    }

    // A heavy car lifts slower on a Ward-Leonard drive, a light one faster.
    void loadChangesTheSpeed() {
        double top[2];
        for (int i = 0; i < 2; ++i) {
            Group g;
            Elevator &e = g.car(0);
            e.setExtraLoad(i == 0 ? 0 : 1300);
            e.registerCarCall(6);
            top[i] = 0;
            runUntil(g, [&] {
                top[i] = std::max(top[i], e.speed());
                return e.door() >= 1;
            }, 60);
        }
        QVERIFY(top[0] > top[1] + 0.05);
    }

    // An overloaded car is not refused: it runs, slower lifting and faster
    // lowering, and gets there.
    // However overloaded, the car never refuses a call: the controller has
    // no way to know better. It lifts its brake and tries, and something in
    // the machine room gives: the fuses, the overload relay or the governor.
    // The building can be taller or shorter than the machine was built for:
    // the cars still answer every floor and stop level at the terminals, and
    // another machine comes with its own floors.
    void floorCountIsAdjustable() {
        for (int profile : {0, 1, 2, 3}) {
            for (int floors : {MinFloors, 3, MaxFloors}) {
                Group g;
                g.configure(profile, 1);
                g.setFloors(floors);
                QCOMPARE(g.profile().floors, floors);
                Elevator &e = g.car(0);
                e.registerCarCall(floors - 1);
                QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 200));
                QCOMPARE(e.nearestFloor(), floors - 1);
                QVERIFY(std::abs(e.position() - (floors - 1) * g.profile().floorHeight) < (profile == 2 ? 0.036 : 0.010));
                g.registerHallCall(0, 1);
                QVERIFY(runUntil(g, [&] { return !g.hallUp(0) && e.nearestFloor() == 0 && e.door() >= 1; }, 200));
            }
        }
        Group g;
        g.configure(0, 2);
        g.setFloors(MaxFloors);
        g.setPassengers(true);
        runUntil(g, [] { return false; }, 300);
        for (int c = 0; c < 2; ++c)
            QVERIFY(!g.car(c).fusesBlown() && !g.car(c).governorTripped());
        g.configure(1, 2);
        QCOMPARE(g.profile().floors, profiles()[1].floors);
        g.setFloors(MaxFloors + 5);
        QCOMPARE(g.profile().floors, MaxFloors);
    }

    // The position indicator is wired through the selector's carriage, so it
    // steps through the floors one at a time, however fast the car runs,
    // however far the advancer leads, and on inspection.
    void indicatorNeverSkipsFloors() {
        for (int profile : {0, 1, 2, 3}) {
            Group g;
            g.configure(profile, 2);
            g.setFloors(MaxFloors);
            g.setRatedSpeed(g.profile().maxSpeed);
            g.setPassengers(true);
            int last[2] = {g.car(0).indicatorFloor(), g.car(1).indicatorFloor()};
            QString jumps;
            auto watch = [&] {
                for (int c = 0; c < 2; ++c) {
                    const int now = g.car(c).indicatorFloor();
                    if (std::abs(now - last[c]) > 1 && jumps.size() < 200)
                        jumps += QString("car %1 %2→%3 at %4 s; ").arg(c).arg(last[c] + 1).arg(now + 1).arg(g.time(), 0, 'f', 2);
                    last[c] = now;
                }
                return false;
            };
            g.car(0).registerCarCall(MaxFloors - 1);
            runUntil(g, watch, 400);
            // A long run on inspection, and back to automatic.
            g.setPassengers(false);
            runUntil(g, [&] { watch(); return g.quiescent(); }, 300);
            Elevator &e = g.car(0);
            e.setInspection(true);
            runUntil(g, watch, 1);
            e.setInspectionRun(-1);
            runUntil(g, watch, 30);
            e.setInspectionRun(0);
            e.setInspection(false);
            runUntil(g, [&] { watch(); return g.quiescent(); }, 120);
            QVERIFY2(jumps.isEmpty(), qPrintable(QString("profile %1: %2").arg(profile).arg(jumps)));
        }
    }

    // The advancer never moves while the doors are open or closing; it runs out only once the doors are closed
    // and locked and the car is ready to run.
    void advancerWaitsForTheDoors() {
        for (int profile : {0}) {
            Group g;
            g.configure(profile, 2);
            g.setPassengers(true);
            const double H = g.profile().floorHeight;
            QString bad;
            runUntil(g, [&] {
                for (int c = 0; c < 2; ++c) {
                    const Elevator &e = g.car(c);
                    const bool doorsShut = e.picked(Elevator::GS) && e.picked(Elevator::DL);
                    if (doorsShut || e.direction() != 0 || std::abs(e.speed()) > 0.001)
                        continue;
                    const int floor = e.nearestFloor();
                    if ((e.advancerFloor() != floor || std::abs(e.carriage() - floor * H) > 1e-3) && bad.isEmpty())
                        bad = QString("car %1 at floor %2, advancer %3, doors %4, at %5 s")
                                  .arg(c).arg(floor + 1).arg(e.advancerFloor() + 1).arg(e.door()).arg(g.time());
                }
                return false;
            }, 400);
            QVERIFY2(bad.isEmpty(), qPrintable(QString("profile %1: %2").arg(profile).arg(bad)));
        }
    }

    void overloadedCarAlwaysTries() {
        for (int profile : {0, 1, 2, 3}) {
            for (double over : {2.0, 2.5}) {
                Group g;
                g.configure(profile, 1);
                Elevator &e = g.car(0);
                e.setExtraLoad(g.profile().capacity * over);
                runUntil(g, [] { return false; }, 2);
                QVERIFY2(std::abs(e.speed()) < 1e-6, "the brake holds a standing car");
                e.registerCarCall(g.profile().floors - 1);
                bool tried = false;
                QVERIFY2(runUntil(g, [&] {
                    tried = tried || (e.picked(Elevator::U) && e.picked(Elevator::BK));
                    return e.fusesBlown() || e.overloadTripped() || e.governorTripped();
                }, 60), qPrintable(QString("%1 at %2").arg(profile).arg(over)));
                QVERIFY(tried);
            }
        }
    }

    void overloadedCarStillRuns() {
        Group g;
        Elevator &e = g.car(0);
        e.setExtraLoad(g.profile().capacity * 1.2);
        e.registerCarCall(4);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 4);
        QVERIFY(!e.fusesBlown());
    }

    // Far past capacity, lifting draws more than twice the motor's rated
    // current; the main fuses blow, the controller goes dead, and the brake
    // sets wherever the car is. New fuses, and the car finds a floor.
    void heavyOverloadBlowsTheFuses() {
        Group g;
        Elevator &e = g.car(0);
        e.setExtraLoad(g.profile().capacity * 1.7);
        e.registerCarCall(7);
        QVERIFY(runUntil(g, [&] { return e.fusesBlown(); }, 60));
        QVERIFY(runUntil(g, [&] { return e.speed() == 0 && !e.picked(Elevator::BK); }, 5));
        QVERIFY(!e.picked(Elevator::SAF));
        QVERIFY(!e.carCall(7));
        QVERIFY(e.nearestFloor() < 7);
        e.setExtraLoad(0);
        QVERIFY(e.replaceFuses());
        QVERIFY(runUntil(g, [&] { return g.quiescent(); }, 120));
        const double H = g.profile().floorHeight;
        QVERIFY2(std::abs(e.position() - e.nearestFloor() * H) < 0.02, qPrintable(QString::number(e.position())));
    }

    // A long run of overloaded trips heats the motor until its thermal
    // overload relay opens the safety string. It resets only once cool.
    void longOverloadTripsTheOverloadRelay() {
        Group g;
        Elevator &e = g.car(0);
        e.setExtraLoad(g.profile().capacity * 1.45);
        e.registerCarCall(7);
        bool open = false;
        QVERIFY(runUntil(g, [&] {
            if (e.door() >= 1 && !open)
                e.registerCarCall(7 - e.nearestFloor());
            open = e.door() >= 1;
            return e.overloadTripped();
        }, 300));
        QVERIFY(!e.fusesBlown());
        QVERIFY(runUntil(g, [&] { return !e.picked(Elevator::OL) && !e.picked(Elevator::SAF); }, 1));
        QVERIFY(!e.resetOverload());
        e.setExtraLoad(0);
        QVERIFY(runUntil(g, [&] { return e.motorHeat() < 0.6; }, 120));
        QVERIFY(e.resetOverload());
        QVERIFY(runUntil(g, [&] { return e.picked(Elevator::SAF); }, 1));
    }

    // Standing, the brake holds even a heavily overloaded car; sent down, the
    // motor cannot hold it back nor the brake stop it, and it runs away. The
    // governor opens its switch, then grips its rope and sets the car's
    // safeties. The
    // governor and the safety switch are reset by hand, and the safeties are
    // freed by running the car up on inspection.
    void runawayTripsTheGovernor() {
        Group g;
        Elevator &e = g.car(0);
        e.registerCarCall(7);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        runUntil(g, [&] { return e.door() <= 0; }, 20);
        e.setExtraLoad(g.profile().capacity * 2.2);
        runUntil(g, [] { return false; }, 3);
        QVERIFY(std::abs(e.speed()) < 1e-6);
        e.registerCarCall(0);
        QVERIFY(runUntil(g, [&] { return e.safetiesSet(); }, 40));
        QVERIFY(e.governorTripped());
        QVERIFY(e.safetySwitchOpen());
        QVERIFY(runUntil(g, [&] { return e.speed() == 0; }, 5));
        const double held = e.position();
        runUntil(g, [] { return false; }, 5);
        QVERIFY(std::abs(e.position() - held) < 0.02);
        QVERIFY(!e.picked(Elevator::SAF));

        e.setExtraLoad(0);
        if (e.fusesBlown())
            QVERIFY(e.replaceFuses());
        QVERIFY(e.resetGovernor());
        QVERIFY(e.resetSafetySwitch());
        e.setInspection(true);
        QVERIFY(runUntil(g, [&] { return e.picked(Elevator::INS) && e.picked(Elevator::SAF); }, 2));
        e.setInspectionRun(1);
        QVERIFY(runUntil(g, [&] { return !e.safetiesSet(); }, 10));
        e.setInspectionRun(0);
        e.setInspection(false);
        QVERIFY(runUntil(g, [&] { return g.quiescent(); }, 120));
        QVERIFY(std::abs(e.position() - e.nearestFloor() * g.profile().floorHeight) < 0.02);
    }

    // On inspection the car buttons are dead, the doors stay shut, and the
    // car moves at inspection speed only while a button is held.
    void inspectionRunsOnlyWhileHeld() {
        for (int profile = 0; profile < 4; ++profile) {
            Group g;
            g.configure(profile, 1);
            Elevator &e = g.car(0);
            e.setInspection(true);
            e.registerCarCall(3);
            QVERIFY(!e.carCall(3));
            runUntil(g, [] { return false; }, 1);
            QVERIFY(e.picked(Elevator::INS));
            e.setInspectionRun(1);
            double fastest = 0;
            runUntil(g, [&] {
                fastest = std::max(fastest, e.speed());
                return false;
            }, 6);
            QVERIFY2(e.position() > 0.5, qPrintable(QString::number(e.position())));
            QVERIFY(fastest <= e.inspectionSpeed() * 1.12);
            QCOMPARE(e.door(), 0.0);
            e.setInspectionRun(0);
            QVERIFY(runUntil(g, [&] { return e.speed() == 0; }, 2));
            const double stood = e.position();
            runUntil(g, [] { return false; }, 3);
            QVERIFY(std::abs(e.position() - stood) < 0.005);
        }
    }

    // A relay wedged out by hand stops what depends on it; one held in by
    // hand acts as if its coil were energised.
    void relaysForcedByHand() {
        Group g;
        Elevator &e = g.car(0);
        e.bank().force(e.role(Elevator::SAF), -1);
        e.registerCarCall(3);
        runUntil(g, [] { return false; }, 5);
        QCOMPARE(e.position(), e.stretch() > 0 ? e.position() : 0.0);
        QVERIFY(e.direction() == 0 && std::abs(e.position()) < 0.01);
        e.bank().force(e.role(Elevator::SAF), 0);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 3);
        // A car call relay held in sends the car there, and keeps it coming.
        runUntil(g, [&] { return e.door() <= 0; }, 20);
        e.bank().force(e.carCallRelay(6), 1);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 6);
        QVERIFY(e.carCall(6));
    }

    // The dispatcher gives each hall call to one car by its assignment relay,
    // and throws a car's calls over to the other when it leaves service.
    void dispatcherAssignsAndThrowsOver() {
        Group g;
        g.configure(0, 2);
        g.car(1).registerCarCall(6);
        QVERIFY(runUntil(g, [&] { return g.car(1).door() >= 1; }, 60));
        runUntil(g, [&] { return g.car(1).door() <= 0; }, 20);
        QVERIFY(g.parked(0));
        g.registerHallCall(4, -1);
        QVERIFY(runUntil(g, [&] { return g.assigned(1, 4, -1); }, 1));
        QVERIFY(!g.assigned(0, 4, -1));
        // Car B goes onto inspection before it gets there.
        g.car(1).setInspection(true);
        QVERIFY(runUntil(g, [&] { return g.assigned(0, 4, -1); }, 2));
        QVERIFY(runUntil(g, [&] { return g.car(0).door() >= 1; }, 60));
        QCOMPARE(g.car(0).nearestFloor(), 4);
    }

    // The rated speed is adjustable: the car runs at what it is set to.
    void ratedSpeedIsAdjustable() {
        for (double v : {0.75, 2.5}) {
            Group g;
            g.setRatedSpeed(v);
            Elevator &e = g.car(0);
            e.setExtraLoad(g.profile().capacity * 0.45);
            e.registerCarCall(7);
            double fastest = 0;
            QVERIFY(runUntil(g, [&] {
                fastest = std::max(fastest, e.speed());
                return e.door() >= 1;
            }, 90));
            QVERIFY2(std::abs(fastest - v) < 0.06 * v, qPrintable(QString("%1 %2").arg(v).arg(fastest)));
            QVERIFY(!e.governorTripped());
        }
    }

    // There is no load-weighing switch: a full car stops for hall calls in
    // its direction all the same.
    void fullCarStillAnswersHallCalls() {
        Group g;
        Elevator &e = g.car(0);
        e.setExtraLoad(g.profile().capacity * 0.95);
        e.registerCarCall(5);
        g.registerHallCall(3, 1);
        QVERIFY(runUntil(g, [&] { return e.door() >= 1; }, 60));
        QCOMPARE(e.nearestFloor(), 3);
        QVERIFY(!g.hallUp(3));
    }

    // Worn ropes on a worn sheave let an unbalanced car creep off the floor,
    // and it relevels again and again.
    void wornRopesCreep() {
        Group g;
        Elevator &e = g.car(0);
        e.setRopeWear(1.0);
        e.setExtraLoad(1300);
        int relevels = 0;
        runUntil(g, [&] {
            for (const auto &event : g.takeEvents())
                if (event.bank == 1 && event.picked && event.relay == e.role(Elevator::RL))
                    ++relevels;
            return false;
        }, 120);
        QVERIFY2(relevels >= 2, qPrintable(QString::number(relevels)));
        QVERIFY(std::abs(e.position()) < 0.012);
    }

    // Two cars: the one parked at the lobby leaves a hall call to the free car.
    void duplexSendsTheFreeCar() {
        Group g;
        g.configure(0, 2);
        runUntil(g, [] { return false; }, 1);
        QVERIFY(g.parked(0));
        QVERIFY(!g.parked(1));
        g.registerHallCall(5, -1);
        QVERIFY(runUntil(g, [&] { return g.car(1).door() >= 1; }, 60));
        QCOMPARE(g.car(1).nearestFloor(), 5);
        QVERIFY(std::abs(g.car(0).position()) < 0.01);
        QVERIFY(!g.hallDown(5));
    }

    // With both cars away, the first to stand idle a while comes home.
    void duplexReturnsACarToTheLobby() {
        Group g;
        g.configure(0, 2);
        g.car(0).registerCarCall(6);
        g.car(1).registerCarCall(3);
        QVERIFY(runUntil(g, [&] { return g.car(0).nearestFloor() == 6 && g.car(1).nearestFloor() == 3; }, 60));
        QVERIFY(runUntil(g, [&] { return g.parked(0) || g.parked(1); }, 120));
        QVERIFY(g.car(0).nearestFloor() == 6 || g.car(1).nearestFloor() == 3);
    }

    // People arrive, ride and leave on their own.
    void passengersRide() {
        Group g;
        g.configure(0, 2);
        g.setPassengers(true);
        int rode = 0;
        runUntil(g, [&] {
            rode = std::max(rode, g.car(0).passengers() + g.car(1).passengers());
            return false;
        }, 400);
        QVERIFY(rode > 0);
        int waiting = 0;
        for (int f = 0; f < g.profile().floors; ++f)
            waiting += g.waiting(f, 1) + g.waiting(f, -1);
        QVERIFY2(waiting < 25, qPrintable(QString::number(waiting)));
    }

    void backendLightsTheCallRelay() {
        Backend backend;
        backend.carCall(3);
        backend.advance(0.1);
        const int relay = backend.carCallRelays().at(3).toInt();
        QVERIFY(backend.relayPicked().at(relay).toBool());
        QVERIFY(!backend.log().isEmpty());
        backend.reset();
        QVERIFY(!backend.relayPicked().at(relay).toBool());
        QVERIFY(backend.log().isEmpty());
    }

    void backendSwitchesMachines() {
        Backend backend;
        auto names = [](const QVariantList &relays) {
            QStringList list;
            for (const auto &relay : relays)
                list << relay.toMap().value("name").toString();
            return list;
        };
        backend.setProfile(1);
        QCOMPARE(backend.floors(), 10);
        QVERIFY(names(backend.relays()).contains("UPL"));
        QVERIFY(!names(backend.relays()).contains("1A"));
        backend.setProfile(2);
        QVERIFY(names(backend.relays()).contains("3FL"));
        QVERIFY(!names(backend.relays()).contains("MG"));
        backend.setCarCount(2);
        QCOMPARE(backend.carCount(), 2);
        QVERIFY(names(backend.groupRelays()).contains("PA"));
        backend.selectCar(1);
        QCOMPARE(backend.selectedCar(), 1);
        backend.setExtraLoad(500);
        QCOMPARE(backend.group().car(1).extraLoad(), 500.0);
        QCOMPARE(backend.group().car(0).extraLoad(), 0.0);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // A digit registers a car call, which lights its button.
        QTest::keyClick(window, Qt::Key_4);
        QTRY_VERIFY(backend.group().car(0).carCall(3));
        auto *button = item(window->contentItem(), "carButton3");
        QVERIFY(button);
        QTRY_VERIFY(button->property("lit").toBool());

        // A hall button registers a hall call.
        auto *hall = item(window->contentItem(), "hallDown5");
        QVERIFY(hall);
        QTest::mouseClick(window, Qt::LeftButton, {}, hall->mapToScene(QPointF(9, 9)).toPoint());
        QTRY_VERIFY(backend.group().hallDown(5));

        // The stop switch: S toggles it, and the button shows it.
        QTest::keyClick(window, Qt::Key_S);
        QVERIFY(!backend.stopSwitch());
        QTRY_VERIFY(item(window->contentItem(), "stopSwitch")->property("lit").toBool());
        QTest::keyClick(window, Qt::Key_S);
        QVERIFY(backend.stopSwitch());

        // Run the machine and the indicator follows the advancer.
        backend.advance(20);
        auto *indicator = item(window->contentItem(), "indicator0");
        QVERIFY(indicator);
        QCOMPARE(indicator->property("text").toString(), QString::number(backend.advancerFloor() + 1));

        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(backend.paused());
        QTest::keyClick(window, Qt::Key_Space);
        QVERIFY(!backend.paused());

        // Freight from the keyboard moves the slider and the reading.
        QTest::keyClick(window, Qt::Key_Equal);
        // 200 lb a press.
        QVERIFY(std::abs(backend.extraLoad() - 200 / 2.20462) < 1e-6);
        QTRY_VERIFY(std::abs(item(window->contentItem(), "loadSlider")->property("value").toDouble() - backend.extraLoad()) < 1e-6);

        // Each machine loads its own selector without a warning; the
        // Westinghouse has ten floors, so 0 is a car call to the tenth.
        QTest::keyClick(window, Qt::Key_M);
        QCOMPARE(backend.profileId(), QString("westinghouse"));
        QTRY_VERIFY(item(window->contentItem(), "advanceCarriage"));
        QTest::keyClick(window, Qt::Key_0);
        QTRY_VERIFY(backend.group().car(0).carCall(9));
        QTest::keyClick(window, Qt::Key_M);
        QCOMPARE(backend.profileId(), QString("ac"));
        QTRY_VERIFY(item(window->contentItem(), "carTopSwitch"));
        // The all-relay car: a stepping switch for a selector, with the
        // reset and homing relays beside it, and a row of relays at every
        // landing. A click on any of them puts a hand on it: with the homing
        // relay held in, the car stands at the bottom landing, where its
        // stepper is home, and won't leave for a call until it is let go.
        QTest::keyClick(window, Qt::Key_M);
        QCOMPARE(backend.profileId(), QString("relay"));
        QTRY_VERIFY(item(window->contentItem(), "stepper"));
        QTRY_VERIFY(item(window->contentItem(), "wiper"));
        QTRY_VERIFY(item(window->contentItem(), "carInductors"));
        QTRY_VERIFY(item(window->contentItem(), "floorRelays11"));
        {
            const Elevator &e = backend.group().car(0);
            QQuickItem *relays = item(window->contentItem(), "stepperRelays");
            QVERIFY(relays);
            QList<QQuickItem *> cards;
            QStringList names;
            for (QQuickItem *card : relays->childItems())
                if (card->property("name").isValid()) {
                    cards << card;
                    names << card->property("name").toString();
                }
            QCOMPARE(names, QStringList({"UTR", "DTR", "HR"}));
            QQuickItem *hr = cards.last();
            QTest::mouseClick(window, Qt::LeftButton, {}, hr->mapToScene(QPointF(hr->width() / 2, hr->height() / 2)).toPoint());
            QTRY_COMPARE(e.bank().relays()[e.role(Elevator::HR)].forced, 1);
            QTest::keyClick(window, Qt::Key_5);
            QTRY_VERIFY_WITH_TIMEOUT(e.carCall(4) && e.picked(Elevator::GR), 15000);
            QTest::qWait(600);
            QCOMPARE(e.direction(), 0);
            backend.releaseRelays();
            QTRY_COMPARE(e.direction(), 1);
        }
        {
            QQuickItem *row = item(window->contentItem(), "floorRelays3");
            QVERIFY(row && !row->childItems().isEmpty());
            QQuickItem *fl = row->childItems().first();
            QTest::mouseClick(window, Qt::LeftButton, {}, fl->mapToScene(QPointF(fl->width() / 2, fl->height() / 2)).toPoint());
            const Elevator &e = backend.group().car(0);
            QTRY_COMPARE(e.bank().relays()[e.floorRelay(3)].forced, 1);
            backend.releaseRelays();
        }
        QTest::keyClick(window, Qt::Key_M);
        QCOMPARE(backend.profileId(), QString("otis"));
        QTRY_VERIFY(item(window->contentItem(), "advancer"));

        // Two cars: two shafts, and Tab selects the other.
        QTest::keyClick(window, Qt::Key_G);
        QCOMPARE(backend.carCount(), 2);
        QTRY_VERIFY(item(window->contentItem(), "car1"));
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(backend.selectedCar(), 1);
        // Both cars' selectors, car stations and relay panels are shown at
        // once, and each car's buttons work its own car.
        window->resize(2540, 1400);
        QTRY_VERIFY(item(window->contentItem(), "selectorPanel1"));
        auto visible = [](const QList<QQuickItem *> &list) {
            return std::count_if(list.begin(), list.end(), [](QQuickItem *i) { return i->isVisible(); });
        };
        QTRY_COMPARE(visible(items(window->contentItem(), "relay_SAF")), 2);
        const auto sixes = items(window->contentItem(), "carButton5");
        QCOMPARE(sixes.size(), 2);
        QTest::mouseClick(window, Qt::LeftButton, {}, sixes[0]->mapToScene(QPointF(sixes[0]->width() / 2, sixes[0]->height() / 2)).toPoint());
        QTRY_VERIFY(backend.group().car(0).carCall(5));
        QVERIFY(!backend.group().car(1).carCall(5));
        QCOMPARE(backend.selectedCar(), 0);
        QTest::mouseClick(window, Qt::LeftButton, {}, sixes[1]->mapToScene(QPointF(sixes[1]->width() / 2, sixes[1]->height() / 2)).toPoint());
        QTRY_VERIFY(backend.group().car(1).carCall(5));
        QCOMPARE(backend.selectedCar(), 1);
        window->resize(1480, 940);
        QTest::keyClick(window, Qt::Key_P);
        QVERIFY(backend.passengersOn());
        backend.advance(60);
        auto *dispatcher = item(window->contentItem(), "dispatcher");
        QVERIFY(dispatcher && dispatcher->isVisible());
        QTest::keyClick(window, Qt::Key_P);
        QTest::keyClick(window, Qt::Key_G);
        QCOMPARE(backend.carCount(), 1);

        // The floor count, from the keyboard and the stepper.
        const int floors = backend.floors();
        QTest::keyClick(window, Qt::Key_PageUp);
        QCOMPARE(backend.floors(), floors + 1);
        QTRY_VERIFY(item(window->contentItem(), QString("carButton%1").arg(floors)));
        auto *fewer = item(window->contentItem(), "fewerFloors");
        QVERIFY(fewer);
        QTest::mouseClick(window, Qt::LeftButton, {}, fewer->mapToScene(QPointF(fewer->width() / 2, fewer->height() / 2)).toPoint());
        QCOMPARE(backend.floors(), floors);

        // A click on a relay holds it in by hand; a right click wedges it
        // out; H lets go of everything.
        auto *saf = item(window->contentItem(), "relay_SAF");
        QVERIFY(saf);
        const QPoint centre = saf->mapToScene(QPointF(saf->width() / 2, saf->height() / 2)).toPoint();
        QTest::mouseClick(window, Qt::RightButton, {}, centre);
        const int safIndex = backend.group().car(0).role(Elevator::SAF);
        QTRY_COMPARE(backend.relayForced().at(safIndex).toInt(), -1);
        QVERIFY(!backend.group().car(0).picked(Elevator::SAF));
        QTest::keyClick(window, Qt::Key_H);
        QTRY_COMPARE(backend.relayForced().at(safIndex).toInt(), 0);

        // Inspection: I, then the up arrow held runs the car.
        QTest::keyClick(window, Qt::Key_I);
        QVERIFY(backend.inspection());
        backend.advance(4);
        const double before = backend.position();
        QTest::keyPress(window, Qt::Key_Up);
        QCOMPARE(backend.inspectionRun(), 1);
        backend.advance(8);
        QTest::keyRelease(window, Qt::Key_Up);
        QCOMPARE(backend.inspectionRun(), 0);
        QVERIFY2(backend.position() > before + 0.2, qPrintable(QString("%1 %2").arg(before).arg(backend.position())));
        QTest::keyClick(window, Qt::Key_I);
        QVERIFY(!backend.inspection());

        // The rated speed, from the keyboard.
        const double rated = backend.ratedSpeed();
        QTest::keyClick(window, Qt::Key_Period);
        QVERIFY(backend.ratedSpeed() > rated);
        QTRY_VERIFY(std::abs(item(window->contentItem(), "speedSlider")->property("value").toDouble() - backend.ratedSpeed()) < 1e-9);

        // Brake wear and wear and tear, and breakdowns, from the keyboard;
        // a burnt coil shows on its card until the mechanic repairs it.
        QTest::keyClick(window, Qt::Key_L);
        QTest::keyClick(window, Qt::Key_Y);
        QTest::keyClick(window, Qt::Key_Y);
        QVERIFY(std::abs(backend.brakeWear() - 0.1) < 1e-9);
        QVERIFY(std::abs(backend.wear() - 0.2) < 1e-9);
        QTRY_VERIFY(std::abs(item(window->contentItem(), "tearSlider")->property("value").toDouble() - 0.2) < 1e-9);
        QVERIFY(std::abs(backend.group().car(0).wear() - 0.2) < 1e-9);
        QVERIFY(!backend.breakdowns());
        QTest::keyClick(window, Qt::Key_B);
        QVERIFY(backend.breakdowns());
        QTest::keyClick(window, Qt::Key_B);
        QVERIFY(!backend.breakdowns());
        // Breakdowns come together, each on its own line in the machine
        // room with its own remedy; K sees to them all.
        {
            Elevator &e = backend.group().car(0);
            QVERIFY(item(window->contentItem(), "breakdown0"));
            QVERIFY(!item(window->contentItem(), "breakdown1"));
            e.fail(Elevator::Fault::BrakeDrag);
            e.fail(Elevator::Fault::BurntCoil, e.role(Elevator::A2));
            backend.advance(0.1);
            QTRY_COMPARE(backend.faults().size(), 2);
            QTRY_VERIFY(item(window->contentItem(), "breakdown1"));
            QQuickItem *replace = item(window->contentItem(), "repair0");
            QVERIFY(replace && replace->isVisible());
            QTest::mouseClick(window, Qt::LeftButton, {}, replace->mapToScene(QPointF(replace->width() / 2, replace->height() / 2)).toPoint());
            QTRY_COMPARE(backend.faults().size(), 1);
            QVERIFY(e.burntRelays().empty() && e.brakeDragging());
            QTest::keyClick(window, Qt::Key_K);
            QTRY_COMPARE(backend.faults().size(), 0);
            QVERIFY(!e.brakeDragging());
        }

        // Acceleration, deceleration and jerk, from the keyboard, with the
        // sliders following.
        const Ride ride = backend.group().ride();
        QTest::keyClick(window, Qt::Key_U);
        QTest::keyClick(window, Qt::Key_D, Qt::ShiftModifier);
        QTest::keyClick(window, Qt::Key_J);
        QVERIFY(backend.acceleration() > ride.acceleration);
        QVERIFY(backend.deceleration() < ride.deceleration);
        QVERIFY(backend.jerk() > ride.jerk || ride.jerk >= MaxJerk);
        QTRY_VERIFY(std::abs(item(window->contentItem(), "accelSlider")->property("value").toDouble() - backend.acceleration()) < 1e-9);
        QTRY_VERIFY(std::abs(item(window->contentItem(), "decelSlider")->property("value").toDouble() - backend.deceleration()) < 1e-9);
        // The car takes the new setting once it stands.
        for (int i = 0; i < 600 && backend.group().car(0).ride().acceleration != backend.acceleration(); ++i)
            backend.advance(0.1);
        QCOMPARE(backend.group().car(0).ride().acceleration, backend.acceleration());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(RelayLiftTests)
#include "relaylift_tests.moc"
