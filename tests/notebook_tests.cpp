#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "store.h"
#include "theme.h"
#include "translator.h"

namespace {
QStringList warnings;
void collect(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    if (type != QtDebugMsg && type != QtInfoMsg)
        warnings.append(message);
}
}

class NotebookTests : public QObject {
    Q_OBJECT

private slots:
    void aMissingFileIsAnEmptyNotebook()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("notes.json"));
        Store::Data data;
        QString error;
        QVERIFY(store.read(&data, &error));
        QVERIFY(data.sections.isEmpty());
        QVERIFY(data.notes.isEmpty());
        QVERIFY(!QFile::exists(store.path()));
    }

    void aNoteGoesIntoItsSection()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("book/notes.json"));
        QString section, id, error;
        QVERIFY2(store.addSection("  Garden\nplans ", &section, &error), qPrintable(error));
        QVERIFY2(store.addNote(section, " Beds ", "Peas\r\nBeans\n", &id, &error), qPrintable(error));
        QCOMPARE(id.size(), 8);

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.sections.size(), 1);
        QCOMPARE(data.sections[0].name, QString("Garden plans"));
        QCOMPARE(data.notes.size(), 1);
        QCOMPARE(data.notes[0].section, section);
        QCOMPARE(data.notes[0].title, QString("Beds"));
        QCOMPARE(data.notes[0].text, QString("Peas\nBeans\n"));
        QVERIFY(data.notes[0].created.isValid());
        QCOMPARE(data.count(section), 1);
    }

    void refusesANamelessSectionAndAnUnknownSection()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("notes.json"));
        QString id, error;
        QVERIFY(!store.addSection("   ", &id, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!store.addNote("nowhere", "Lost", "", &id, &error));
        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QVERIFY(data.notes.isEmpty());
    }

    void editKeepsWhatIsNotGiven()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("notes.json"));
        QString section, other, id, error;
        QVERIFY(store.addSection("One", &section, &error));
        QVERIFY(store.addSection("Two", &other, &error));
        QVERIFY(store.addNote(section, "Title", "Text", &id, &error));

        const QString text = "New text";
        QVERIFY(store.editNote(id, nullptr, &text, nullptr, &error));
        QVERIFY(store.editNote(id, nullptr, nullptr, &other, &error));
        const QString missing = "missing";
        QVERIFY(!store.editNote(id, nullptr, nullptr, &missing, &error));

        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.notes[0].title, QString("Title"));
        QCOMPARE(data.notes[0].text, QString("New text"));
        QCOMPARE(data.notes[0].section, other);
    }

    void reorderStaysInsideTheSection()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("notes.json"));
        QString one, two, a, x, b, error;
        QVERIFY(store.addSection("One", &one, &error));
        QVERIFY(store.addSection("Two", &two, &error));
        QVERIFY(store.addNote(one, "a", "", &a, &error));
        QVERIFY(store.addNote(two, "x", "", &x, &error));
        QVERIFY(store.addNote(one, "b", "", &b, &error));

        QVERIFY(store.reorder(b, -1, &error));
        QCOMPARE(titles(store), QStringList({"b", "x", "a"}));
        // Already on top: stays.
        QVERIFY(store.reorder(b, -1, &error));
        QCOMPARE(titles(store), QStringList({"b", "x", "a"}));
        QVERIFY(store.reorder(b, 1, &error));
        QCOMPARE(titles(store), QStringList({"a", "x", "b"}));
    }

    void aDeletedNoteComesBackInPlace()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("notes.json"));
        QString section, a, b, c, id, error;
        QVERIFY(store.addSection("One", &section, &error));
        QVERIFY(store.addNote(section, "a", "", &a, &error));
        QVERIFY(store.addNote(section, "b", "", &b, &error));
        QVERIFY(store.addNote(section, "c", "", &c, &error));

        QVERIFY(store.removeNote(b, &error));
        QCOMPARE(titles(store), QStringList({"a", "c"}));
        bool wasSection = true;
        QVERIFY(store.restore(&id, &wasSection, &error));
        QCOMPARE(id, b);
        QVERIFY(!wasSection);
        QCOMPARE(titles(store), QStringList({"a", "b", "c"}));
        QVERIFY(!store.restore(&id, &wasSection, &error));
    }

    void aDeletedSectionComesBackWithItsNotes()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("notes.json"));
        QString one, two, id, error;
        QVERIFY(store.addSection("One", &one, &error));
        QVERIFY(store.addSection("Two", &two, &error));
        QVERIFY(store.addNote(one, "a", "", &id, &error));
        QVERIFY(store.addNote(two, "x", "", &id, &error));
        QVERIFY(store.addNote(one, "b", "", &id, &error));

        QVERIFY(store.removeSection(one, &error));
        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.sections.size(), 1);
        QCOMPARE(titles(store), QStringList({"x"}));

        bool wasSection = false;
        QVERIFY(store.restore(&id, &wasSection, &error));
        QVERIFY(wasSection);
        QCOMPARE(id, one);
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.sections[0].id, one);
        QCOMPARE(titles(store), QStringList({"a", "x", "b"}));
    }

    void aNoteComesBackEvenWhenItsSectionIsGone()
    {
        QTemporaryDir dir;
        write(dir.filePath("notes.json"),
              R"({"sections": [], "notes": [], "trash": [{"wholeSection": false, "sectionIndex": 0,
                  "section": {"id": "s1", "name": "Old"}, "positions": [4],
                  "notes": [{"id": "n1", "section": "s1", "title": "Kept"}]}]})");
        Store store(dir.filePath("notes.json"));
        QString id, error;
        QVERIFY2(store.restore(&id, nullptr, &error), qPrintable(error));
        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.sections.size(), 1);
        QCOMPARE(data.sections[0].name, QString("Old"));
        QCOMPARE(data.notes[0].title, QString("Kept"));
    }

    void aFileThatIsNotANotebookIsLeftAlone()
    {
        QTemporaryDir dir;
        write(dir.filePath("notes.json"), "not json");
        Store store(dir.filePath("notes.json"));
        QString id, error;
        QVERIFY(!store.addSection("One", &id, &error));
        QVERIFY(error.contains("left as it is"));
        QCOMPARE(read(dir.filePath("notes.json")), QByteArray("not json"));
    }

    void fieldsOfALaterVersionSurviveASave()
    {
        QTemporaryDir dir;
        write(dir.filePath("notes.json"),
              R"({"version": 2, "owner": "agent", "sections": [{"id": "s", "name": "S", "color": "red"}],
                  "notes": [{"id": "a", "section": "s", "title": "Old", "pinned": true}]})");
        Store store(dir.filePath("notes.json"));
        QString id, error;
        QVERIFY(store.addNote("s", "New", "", &id, &error));

        const QJsonObject object = QJsonDocument::fromJson(read(dir.filePath("notes.json"))).object();
        QCOMPARE(object.value("owner").toString(), QString("agent"));
        QCOMPARE(object.value("sections").toArray()[0].toObject().value("color").toString(), QString("red"));
        QCOMPARE(object.value("notes").toArray().size(), 2);
        QVERIFY(object.value("notes").toArray()[0].toObject().value("pinned").toBool());
    }

    void aNoteWithoutASectionGetsOne()
    {
        QTemporaryDir dir;
        write(dir.filePath("notes.json"), R"({"notes": [{"id": "a", "section": "gone", "title": "Stray"}]})");
        Store store(dir.filePath("notes.json"));
        Store::Data data;
        QString error;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.sections.size(), 1);
        QCOMPARE(data.sections[0].id, QString("gone"));
    }

    void headingAndPreview()
    {
        Note note;
        note.text = "\n  First line \nSecond line\n";
        QCOMPARE(Store::heading(note), QString("First line"));
        QCOMPARE(Store::preview(note), QString("Second line"));
        note.title = "Title";
        QCOMPARE(Store::heading(note), QString("Title"));
        QCOMPARE(Store::preview(note), QString("First line"));
    }

    void sectionsAreFoundByIdOrName()
    {
        QTemporaryDir dir;
        Store store(dir.filePath("notes.json"));
        QString id, error;
        QVERIFY(store.addSection("Garden", &id, &error));
        Store::Data data;
        QVERIFY(store.read(&data, &error));
        QCOMPARE(data.findSection(id), 0);
        QCOMPARE(data.findSection("garden"), 0);
        QCOMPARE(data.findSection("Kitchen"), -1);
    }

    void backendListsTheOpenSectionAndSearchesAll()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("notes.json"));
        QSignalSpy spy(&backend, &Backend::changed);

        // The first note makes a section.
        const QString first = backend.addNote("Peas");
        QVERIFY(!first.isEmpty());
        QCOMPARE(backend.sections().size(), 1);
        const QString one = backend.section();
        backend.save(first, "Peas", "Sow in March");

        const QString two = backend.addSection("Kitchen");
        QCOMPARE(backend.section(), two);
        QVERIFY(backend.notes().isEmpty());
        const QString second = backend.addNote("Bread");
        backend.save(second, "Bread", "Flour, water, march on");

        QCOMPARE(backend.notes().size(), 1);
        QCOMPARE(backend.notes()[0].toMap().value("heading").toString(), QString("Bread"));
        backend.setQuery("MARCH");
        QCOMPARE(backend.notes().size(), 2);
        backend.setQuery("");
        backend.setSection(one);
        QCOMPARE(backend.notes()[0].toMap().value("preview").toString(), QString("Sow in March"));
        QCOMPARE(backend.note(first).value("text").toString(), QString("Sow in March"));
        QVERIFY(spy.count() > 0);

        backend.removeNote(first);
        QVERIFY(!backend.has(first));
        QVERIFY(backend.canRestore());
        backend.setSection(two);
        QCOMPARE(backend.restore(), first);
        QCOMPARE(backend.section(), one);
    }

    void zoomIsBoundedAndKept()
    {
        QTemporaryDir dir;
        {
            Backend backend(dir.filePath("notes.json"));
            QCOMPARE(backend.zoom(), 1.0);
            QSignalSpy spy(&backend, &Backend::zoomChanged);
            backend.setZoom(backend.zoom() + 0.1);
            backend.setZoom(backend.zoom() + 0.1);
            QCOMPARE(backend.zoom(), 1.2);
            QCOMPARE(spy.count(), 2);
            backend.setZoom(9);
            QCOMPARE(backend.zoom(), 2.5);
            backend.setZoom(0.1);
            QCOMPARE(backend.zoom(), 0.7);
            backend.setZoom(1.3);
            QVERIFY(backend.sectionsShown() && backend.notesShown());
            backend.setNotesShown(false);
        }
        Backend again(dir.filePath("notes.json"));
        QCOMPARE(again.zoom(), 1.3);
        QVERIFY(again.sectionsShown());
        QVERIFY(!again.notesShown());
    }

    void backendFollowsAChangeFromOutside()
    {
        QTemporaryDir dir;
        Backend backend(dir.filePath("notes.json"));
        QSignalSpy spy(&backend, &Backend::changed);
        Store store(dir.filePath("notes.json"));
        QString id, error;
        QVERIFY(store.addSection("Outside", &id, &error));
        QTRY_COMPARE(backend.sections().size(), 1);
    }

    void theWindowLoadsWithoutWarnings()
    {
        QTemporaryDir dir;
        Translator translator(dir.filePath("language"));
        Theme theme(dir.path());
        Backend backend(dir.filePath("notes.json"));
        backend.save(backend.addNote("Peas"), "Peas", "Sow in March");

        QQuickStyle::setStyle("Material");
        warnings.clear();
        const auto before = qInstallMessageHandler(collect);
        {
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("translator", &translator);
            engine.rootContext()->setContextProperty("theme", &theme);
            engine.rootContext()->setContextProperty("backend", &backend);
            engine.load(QUrl("qrc:/Main.qml"));
            const bool loaded = !engine.rootObjects().isEmpty();
            QCoreApplication::processEvents();
            if (loaded) {
                // The first note is opened in the editor at once.
                QCOMPARE(engine.rootObjects().first()->property("openId").toString(),
                         backend.notes()[0].toMap().value("id").toString());
            }
            qInstallMessageHandler(before);
            QVERIFY2(loaded, qPrintable(warnings.join("\n")));
        }
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join("\n")));
    }

    void tabGoesThroughTheFields()
    {
        QTemporaryDir dir;
        Translator translator(dir.filePath("language"));
        Theme theme(dir.path());
        Backend backend(dir.filePath("notes.json"));
        backend.save(backend.addNote("Peas"), "Peas", "Sow in March");

        if (QQuickStyle::name() != "Material")
            QQuickStyle::setStyle("Material");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QWindow *window = qobject_cast<QWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        const auto field = [window] { return window->property("field").toString(); };

        // Outside the fields, Tab starts at the title of the open note.
        QCOMPARE(field(), QString());
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(field(), QString("title"));
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(field(), QString("text"));
        // Tab leaves the text of the note and adds nothing to it.
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(field(), QString("section"));
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(field(), QString("search"));
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(field(), QString("title"));
        QTest::keyClick(window, Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(field(), QString("search"));

        // A hidden list is passed over.
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!backend.sectionsShown() && !backend.notesShown());
        QCOMPARE(field(), QString());
        QTest::keyClick(window, Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(field(), QString("text"));
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(field(), QString("title"));
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(field(), QString());
        QCOMPARE(backend.note(backend.notes()[0].toMap().value("id").toString()).value("text").toString(),
                 QString("Sow in March"));
    }

    void themeFallsBack()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
    }

    void translatorPicksPluralForms()
    {
        QTemporaryDir dir;
        write(dir.filePath("language"), "ru\n");
        Translator translator(dir.filePath("language"));
        QCOMPARE(translator.language(), QString("ru"));
        QCOMPARE(translator.translate("Main", "%n notes", nullptr, 1), QString("%n заметка"));
        QCOMPARE(translator.translate("Main", "%n notes", nullptr, 3), QString("%n заметки"));
        QCOMPARE(translator.translate("Main", "%n notes", nullptr, 5), QString("%n заметок"));
        QCOMPARE(translator.translate("Main", "Search"), QString("Поиск"));
    }

    void everyWindowStringIsTranslated()
    {
        QFile qml(":/Main.qml");
        QVERIFY(qml.open(QIODevice::ReadOnly));
        const QString source = QString::fromUtf8(qml.readAll());
        const QJsonObject russian = QJsonDocument::fromJson(read(":/i18n/ru.json")).object();
        QVERIFY(!russian.isEmpty());
        QRegularExpression call("qsTr\\(\"([^\"]+)\"");
        auto matches = call.globalMatch(source);
        int count = 0;
        while (matches.hasNext()) {
            const QString text = matches.next().captured(1);
            QVERIFY2(russian.contains(text), qPrintable("No Russian for: " + text));
            ++count;
        }
        QVERIFY(count > 20);
    }

private:
    static QStringList titles(const Store &store)
    {
        Store::Data data;
        QString error;
        store.read(&data, &error);
        QStringList list;
        for (const Note &note : data.notes)
            list.append(note.title);
        return list;
    }

    static void write(const QString &path, const QByteArray &contents)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

    static QByteArray read(const QString &path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
};

QTEST_MAIN(NotebookTests)
#include "notebook_tests.moc"
