#include "store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace {
QString stamp(const QDateTime &time) {
    return time.isValid() ? time.toUTC().toString(Qt::ISODate) : QString();
}

QDateTime fromStamp(const QJsonValue &value) {
    return QDateTime::fromString(value.toString(), Qt::ISODate);
}

template <typename T> QJsonArray toArray(const QList<T> &items) {
    QJsonArray array;
    for (const T &item : items)
        array.append(item.toJson());
    return array;
}

QList<Note> notesFrom(const QJsonValue &value) {
    QList<Note> notes;
    for (const auto &entry : value.toArray()) {
        const Note note = Note::fromJson(entry.toObject());
        if (!note.id.isEmpty())
            notes.append(note);
    }
    return notes;
}

bool fail(QString *error, const QString &message) {
    if (error)
        *error = message;
    return false;
}

bool idTaken(const Store::Data &data, const QString &id) {
    if (data.sectionIndex(id) >= 0 || data.noteIndex(id) >= 0)
        return true;
    for (const Deleted &deleted : data.trash) {
        if (deleted.section.id == id)
            return true;
        for (const Note &note : deleted.notes)
            if (note.id == id)
                return true;
    }
    return false;
}

QString newId(const Store::Data &data) {
    QString id;
    do {
        id = QUuid::createUuid().toString(QUuid::Id128).left(8);
    } while (idTaken(data, id));
    return id;
}

void keep(Store::Data &data, const Deleted &deleted) {
    data.trash.append(deleted);
    while (data.trash.size() > Store::MaxTrash)
        data.trash.removeFirst();
}
}

QJsonObject Section::toJson() const {
    QJsonObject object = raw;
    object["id"] = id;
    object["name"] = name;
    object["created"] = stamp(created);
    return object;
}

Section Section::fromJson(const QJsonObject &object) {
    Section section;
    section.raw = object;
    section.id = object.value("id").toString();
    section.name = Store::cleanTitle(object.value("name").toString());
    section.created = fromStamp(object.value("created"));
    return section;
}

QJsonObject Note::toJson() const {
    QJsonObject object = raw;
    object["id"] = id;
    object["section"] = section;
    object["title"] = title;
    object["text"] = text;
    object["created"] = stamp(created);
    object["modified"] = stamp(modified);
    return object;
}

Note Note::fromJson(const QJsonObject &object) {
    Note note;
    note.raw = object;
    note.id = object.value("id").toString();
    note.section = object.value("section").toString();
    note.title = Store::cleanTitle(object.value("title").toString());
    note.text = Store::cleanText(object.value("text").toString());
    note.created = fromStamp(object.value("created"));
    note.modified = fromStamp(object.value("modified"));
    return note;
}

QJsonObject Deleted::toJson() const {
    QJsonArray places;
    for (int position : positions)
        places.append(position);
    return QJsonObject{{"wholeSection", wholeSection}, {"section", section.toJson()},
                       {"sectionIndex", sectionIndex}, {"notes", toArray(notes)}, {"positions", places}};
}

Deleted Deleted::fromJson(const QJsonObject &object) {
    Deleted deleted;
    deleted.wholeSection = object.value("wholeSection").toBool();
    deleted.section = Section::fromJson(object.value("section").toObject());
    deleted.sectionIndex = object.value("sectionIndex").toInt();
    deleted.notes = notesFrom(object.value("notes"));
    for (const auto &place : object.value("positions").toArray())
        deleted.positions.append(place.toInt());
    return deleted;
}

int Store::Data::sectionIndex(const QString &id) const {
    for (int i = 0; i < sections.size(); ++i)
        if (sections[i].id == id)
            return i;
    return -1;
}

int Store::Data::noteIndex(const QString &id) const {
    for (int i = 0; i < notes.size(); ++i)
        if (notes[i].id == id)
            return i;
    return -1;
}

int Store::Data::findSection(const QString &idOrName) const {
    const int byId = sectionIndex(idOrName);
    if (byId >= 0)
        return byId;
    for (int i = 0; i < sections.size(); ++i)
        if (sections[i].name.compare(idOrName.trimmed(), Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

int Store::Data::count(const QString &sectionId) const {
    int count = 0;
    for (const Note &note : notes)
        if (note.section == sectionId)
            ++count;
    return count;
}

Store::Store(const QString &path) : m_path(path.isEmpty() ? defaultPath() : path) {}

QString Store::defaultPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/notebook/notes.json";
}

// One line, no control characters, not longer than a line can show.
QString Store::cleanTitle(const QString &title) {
    static const QRegularExpression control("[\\x00-\\x1f\\x7f]");
    return QString(title).replace(control, " ").simplified().left(MaxTitle);
}

// Line breaks and tabs stay; the other control characters go.
QString Store::cleanText(const QString &text) {
    static const QRegularExpression control("[\\x00-\\x08\\x0b\\x0c\\x0e-\\x1f\\x7f]");
    return QString(text).replace("\r\n", "\n").replace('\r', '\n').remove(control);
}

QString Store::heading(const Note &note) {
    if (!note.title.isEmpty())
        return note.title;
    for (const QString &line : note.text.split('\n'))
        if (!line.trimmed().isEmpty())
            return cleanTitle(line);
    return QString();
}

QString Store::preview(const Note &note) {
    bool skipped = !note.title.isEmpty();
    for (const QString &line : note.text.split('\n')) {
        if (line.trimmed().isEmpty())
            continue;
        if (skipped)
            return cleanTitle(line);
        skipped = true;
    }
    return QString();
}

bool Store::read(Data *data, QString *error) const {
    *data = Data();
    QFile file(m_path);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly))
        return fail(error, QString("Cannot read %1: %2").arg(m_path, file.errorString()));
    QJsonParseError parse;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parse);
    const QJsonObject object = document.object();
    if (parse.error != QJsonParseError::NoError || !document.isObject()
        || (object.contains("sections") && !object.value("sections").isArray())
        || (object.contains("notes") && !object.value("notes").isArray()))
        return fail(error, QString("%1 is not a notebook; it was left as it is").arg(m_path));

    data->raw = object;
    for (const auto &entry : object.value("sections").toArray()) {
        const Section section = Section::fromJson(entry.toObject());
        if (!section.id.isEmpty() && !section.name.isEmpty())
            data->sections.append(section);
    }
    data->notes = notesFrom(object.value("notes"));
    for (const auto &entry : object.value("trash").toArray())
        data->trash.append(Deleted::fromJson(entry.toObject()));

    // A note is never dropped for lack of a section: the section is made.
    for (const Note &note : data->notes) {
        if (data->sectionIndex(note.section) >= 0)
            continue;
        Section section;
        section.id = note.section;
        section.name = "Notes";
        section.created = note.created;
        data->sections.append(section);
    }
    return true;
}

bool Store::write(const Data &data, QString *error) const {
    QJsonObject object = data.raw;
    object["version"] = 1;
    object["sections"] = toArray(data.sections);
    object["notes"] = toArray(data.notes);
    object["trash"] = toArray(data.trash);
    // Written beside the file and renamed over it, so a crash halfway leaves
    // the old notes whole.
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(object).toJson()) < 0 || !file.commit())
        return fail(error, QString("Cannot write %1: %2").arg(m_path, file.errorString()));
    return true;
}

bool Store::change(const std::function<bool(Data &, QString *)> &apply, QString *error) {
    if (!QDir().mkpath(QFileInfo(m_path).absolutePath()))
        return fail(error, QString("Cannot make the folder for %1").arg(m_path));
    QLockFile lock(m_path + ".lock");
    lock.setStaleLockTime(10000);
    if (!lock.tryLock(5000))
        return fail(error, QString("%1 is in use by another program").arg(m_path));
    Data data;
    return read(&data, error) && apply(data, error) && write(data, error);
}

bool Store::addSection(const QString &name, QString *id, QString *error) {
    const QString clean = cleanTitle(name);
    if (clean.isEmpty())
        return fail(error, "A section needs a name");
    return change([&](Data &data, QString *) {
        Section section;
        section.id = newId(data);
        section.name = clean;
        section.created = QDateTime::currentDateTimeUtc();
        data.sections.append(section);
        if (id) *id = section.id;
        return true;
    }, error);
}

bool Store::renameSection(const QString &id, const QString &name, QString *error) {
    const QString clean = cleanTitle(name);
    if (clean.isEmpty())
        return fail(error, "A section needs a name");
    return change([&](Data &data, QString *problem) {
        const int index = data.sectionIndex(id);
        if (index < 0)
            return fail(problem, QString("No section with the id %1").arg(id));
        data.sections[index].name = clean;
        return true;
    }, error);
}

bool Store::removeSection(const QString &id, QString *error) {
    return change([&](Data &data, QString *problem) {
        const int index = data.sectionIndex(id);
        if (index < 0)
            return fail(problem, QString("No section with the id %1").arg(id));
        Deleted deleted;
        deleted.wholeSection = true;
        deleted.sectionIndex = index;
        deleted.section = data.sections.takeAt(index);
        // Positions as they were before anything was taken out, lowest
        // first: putting the notes back in that order restores the list.
        QList<Note> kept;
        for (int i = 0; i < data.notes.size(); ++i) {
            if (data.notes[i].section == id) {
                deleted.notes.append(data.notes[i]);
                deleted.positions.append(i);
            } else {
                kept.append(data.notes[i]);
            }
        }
        data.notes = kept;
        keep(data, deleted);
        return true;
    }, error);
}

bool Store::addNote(const QString &section, const QString &title, const QString &text, QString *id, QString *error) {
    return change([&](Data &data, QString *problem) {
        if (data.sectionIndex(section) < 0)
            return fail(problem, QString("No section with the id %1").arg(section));
        Note note;
        note.id = newId(data);
        note.section = section;
        note.title = cleanTitle(title);
        note.text = cleanText(text);
        note.created = note.modified = QDateTime::currentDateTimeUtc();
        data.notes.append(note);
        if (id) *id = note.id;
        return true;
    }, error);
}

bool Store::editNote(const QString &id, const QString *title, const QString *text, const QString *section,
                     QString *error) {
    return change([&](Data &data, QString *problem) {
        const int index = data.noteIndex(id);
        if (index < 0)
            return fail(problem, QString("No note with the id %1").arg(id));
        Note &note = data.notes[index];
        if (section && data.sectionIndex(*section) < 0)
            return fail(problem, QString("No section with the id %1").arg(*section));
        const Note before = note;
        if (title) note.title = cleanTitle(*title);
        if (text) note.text = cleanText(*text);
        if (section) note.section = *section;
        // The date says when the words last changed, not when it was opened.
        if (note.title != before.title || note.text != before.text)
            note.modified = QDateTime::currentDateTimeUtc();
        if (note.section != before.section) {
            // A moved note goes to the end of its new section.
            const Note moved = data.notes.takeAt(index);
            data.notes.append(moved);
        }
        return true;
    }, error);
}

bool Store::reorder(const QString &id, int by, QString *error) {
    return change([&](Data &data, QString *problem) {
        const int index = data.noteIndex(id);
        if (index < 0)
            return fail(problem, QString("No note with the id %1").arg(id));
        const int step = by < 0 ? -1 : 1;
        for (int other = index + step; other >= 0 && other < data.notes.size(); other += step) {
            if (data.notes[other].section == data.notes[index].section) {
                data.notes.swapItemsAt(index, other);
                break;
            }
        }
        return true;
    }, error);
}

bool Store::removeNote(const QString &id, QString *error) {
    return change([&](Data &data, QString *problem) {
        const int index = data.noteIndex(id);
        if (index < 0)
            return fail(problem, QString("No note with the id %1").arg(id));
        Deleted deleted;
        deleted.sectionIndex = data.sectionIndex(data.notes[index].section);
        // Kept with the note, in case its section is gone when it comes back.
        deleted.section = data.sections.value(deleted.sectionIndex);
        deleted.positions.append(index);
        deleted.notes.append(data.notes.takeAt(index));
        keep(data, deleted);
        return true;
    }, error);
}

bool Store::restore(QString *id, bool *wasSection, QString *error) {
    return change([&](Data &data, QString *problem) {
        if (data.trash.isEmpty())
            return fail(problem, "Nothing was deleted");
        const Deleted deleted = data.trash.takeLast();
        if (data.sectionIndex(deleted.section.id) < 0 && !deleted.section.id.isEmpty())
            data.sections.insert(qBound(0, deleted.sectionIndex, data.sections.size()), deleted.section);
        for (int i = 0; i < deleted.notes.size(); ++i)
            data.notes.insert(qBound(0, deleted.positions.value(i, data.notes.size()), data.notes.size()),
                              deleted.notes[i]);
        if (wasSection) *wasSection = deleted.wholeSection;
        if (id) *id = deleted.wholeSection || deleted.notes.isEmpty() ? deleted.section.id : deleted.notes.first().id;
        return true;
    }, error);
}
