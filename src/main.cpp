// notebook: notes in sections. With no arguments it opens the window; with a
// command it changes or prints the notes and needs no display, which is how
// scripts and agents use it.

#include <QCoreApplication>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTextStream>
#include <QUrl>

#include "backend.h"
#include "store.h"
#include "theme.h"
#include "translator.h"

namespace {
const char *Version = "0.1.0";

const char *Usage =
    "notebook                               open the window\n"
    "notebook sections                      print the sections\n"
    "notebook list [--section <section>]    print the notes\n"
    "notebook show <id>                     print one note\n"
    "notebook add [<title>] [--section <section>] [--text <text> | --file <path>]\n"
    "notebook edit <id> [--title <title>] [--text <text> | --file <path>] [--section <section>]\n"
    "notebook delete <id>                   delete a note\n"
    "notebook add-section <name>\n"
    "notebook rename-section <section> <name>\n"
    "notebook delete-section <section>      delete a section with its notes\n"
    "notebook restore                       put the last deleted note or section back\n"
    "\n"
    "<section> is the id of a section or its name.\n"
    "--file - reads the text from standard input.\n"
    "Every command takes --json. Errors go to stderr with exit code 1.\n";

int fail(const QString &message) {
    QTextStream(stderr) << "notebook: " << message << "\n";
    return 1;
}

bool readText(const QString &path, QString *text, QString *error) {
    QFile file(path);
    const bool open = path == "-" ? file.open(stdin, QIODevice::ReadOnly) : file.open(QIODevice::ReadOnly);
    if (!open) {
        *error = QString("Cannot read %1: %2").arg(path, file.errorString());
        return false;
    }
    *text = QString::fromUtf8(file.readAll());
    return true;
}

QJsonObject publicNote(const Note &note, const Store::Data &data) {
    QJsonObject object = note.toJson();
    object["sectionName"] = data.sections.value(data.sectionIndex(note.section)).name;
    return object;
}

int command(QStringList args) {
    const bool json = args.removeAll("--json") > 0;
    const QString name = args.takeFirst();

    // Options with a value, taken out of the arguments; what is left is the
    // title, the name or the id.
    QString title, text, file, sectionText;
    bool hasTitle = false, hasText = false, hasFile = false, hasSection = false;
    QStringList rest;
    for (int i = 0; i < args.size(); ++i) {
        const QString &arg = args[i];
        // "--" ends the options: what follows is text, even with a dash.
        if (arg == "--") {
            rest.append(args.mid(i + 1));
            break;
        }
        if (arg == "--title" || arg == "--text" || arg == "--file" || arg == "--section") {
            if (i + 1 >= args.size())
                return fail(QString("%1 needs a value").arg(arg));
            const QString value = args[++i];
            if (arg == "--title") { title = value; hasTitle = true; }
            else if (arg == "--text") { text = value; hasText = true; }
            else if (arg == "--file") { file = value; hasFile = true; }
            else { sectionText = value; hasSection = true; }
        } else if (arg.startsWith("--")) {
            return fail(QString("Unknown option %1").arg(arg));
        } else {
            rest.append(arg);
        }
    }

    Store store;
    Store::Data data;
    QString error, id = rest.value(0);
    if (!store.read(&data, &error))
        return fail(error);
    if (hasFile) {
        if (hasText)
            return fail("Give --text or --file, not both");
        if (!readText(file, &text, &error))
            return fail(error);
        hasText = true;
    }
    QString sectionId;
    if (hasSection) {
        const int index = data.findSection(sectionText);
        if (index < 0)
            return fail(QString("No section %1; notebook sections lists them").arg(sectionText));
        sectionId = data.sections[index].id;
    }

    QTextStream out(stdout);
    auto answer = [&](bool ok) {
        if (!ok)
            return fail(error);
        if (json)
            out << QJsonDocument(QJsonObject{{"ok", true}, {"id", id}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    };

    if (name == "sections") {
        QJsonArray array;
        for (const Section &section : data.sections) {
            const int count = data.count(section.id);
            if (json) {
                QJsonObject object = section.toJson();
                object["count"] = count;
                array.append(object);
            } else {
                out << section.id << "  " << QString::number(count).rightJustified(4) << "  " << section.name << "\n";
            }
        }
        if (json)
            out << QJsonDocument(QJsonObject{{"sections", array}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    if (name == "list") {
        QJsonArray array;
        for (const Note &note : data.notes) {
            if (hasSection && note.section != sectionId)
                continue;
            if (json) {
                // The list is for finding a note; show gives its text.
                QJsonObject object = publicNote(note, data);
                object.remove("text");
                object["heading"] = Store::heading(note);
                array.append(object);
            } else {
                out << note.id << "  " << data.sections.value(data.sectionIndex(note.section)).name << "  "
                    << Store::heading(note) << "\n";
            }
        }
        if (json)
            out << QJsonDocument(QJsonObject{{"notes", array}}).toJson(QJsonDocument::Compact) << "\n";
        return 0;
    }
    if (name == "show") {
        const int index = data.noteIndex(id);
        if (index < 0)
            return fail(QString("No note with the id %1; notebook list shows them").arg(id));
        const Note &note = data.notes[index];
        if (json)
            out << QJsonDocument(publicNote(note, data)).toJson(QJsonDocument::Compact) << "\n";
        else
            out << note.title << "\n\n" << note.text << (note.text.endsWith('\n') ? "" : "\n");
        return 0;
    }
    if (name == "add-section") {
        if (rest.isEmpty())
            return fail("add-section needs a name");
        return answer(store.addSection(rest.join(' '), &id, &error));
    }
    if (name == "rename-section" || name == "delete-section") {
        const int index = data.findSection(id);
        if (index < 0)
            return fail(QString("No section %1; notebook sections lists them").arg(id));
        id = data.sections[index].id;
        if (name == "delete-section")
            return answer(store.removeSection(id, &error));
        if (rest.size() < 2)
            return fail("rename-section needs the section and its new name");
        return answer(store.renameSection(id, rest.mid(1).join(' '), &error));
    }
    if (name == "add") {
        if (!hasSection) {
            // Without a section the note goes to the first one.
            if (data.sections.isEmpty() && !store.addSection("Notes", &sectionId, &error))
                return fail(error);
            if (!data.sections.isEmpty())
                sectionId = data.sections.first().id;
        }
        return answer(store.addNote(sectionId, rest.join(' '), text, &id, &error));
    }
    if (name == "restore")
        return answer(store.restore(&id, nullptr, &error));

    if (name != "edit" && name != "delete")
        return fail(QString("Unknown command %1; see notebook --help").arg(name));
    if (rest.size() != 1)
        return fail(QString("%1 needs one note id; notebook list shows them").arg(name));
    if (name == "delete")
        return answer(store.removeNote(id, &error));
    // edit: what is not given stays as it is.
    return answer(store.editNote(id, hasTitle ? &title : nullptr, hasText ? &text : nullptr,
                                 hasSection ? &sectionId : nullptr, &error));
}

int window(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("notebook");
    app.setApplicationVersion(Version);

    // Matches the window to notebook.desktop, so the compositor (Wayland
    // app_id) and the launcher pick up the installed icon.
    app.setDesktopFileName("notebook");
    app.setWindowIcon(QIcon::fromTheme("notebook"));

    QQuickStyle::setStyle("Material");

    // The font picked under Omarchy's Style > Font is the system's monospace
    // font, the one the bar and its panels are set in.
    QFont font = app.font();
    font.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
    app.setFont(font);

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}
}

int main(int argc, char *argv[]) {
    QStringList args;
    for (int i = 1; i < argc; ++i)
        args.append(QString::fromLocal8Bit(argv[i]));

    if (args.isEmpty() || args.first() == "open")
        return window(argc, argv);

    // A command: no window libraries are started, so it runs without a display.
    QCoreApplication app(argc, argv);
    app.setApplicationName("notebook");
    if (args.first() == "--help" || args.first() == "-h" || args.first() == "help") {
        QTextStream(stdout) << Usage;
        return 0;
    }
    if (args.first() == "--version") {
        QTextStream(stdout) << "notebook " << Version << "\n";
        return 0;
    }
    return command(args);
}
