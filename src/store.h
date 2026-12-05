#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <functional>

// A section holds notes. `raw` keeps whatever else the file held, so a field
// written by a later version survives a save by this one.
struct Section {
    QString id;
    QString name;
    QDateTime created;
    QJsonObject raw;

    QJsonObject toJson() const;
    static Section fromJson(const QJsonObject &object);
};

struct Note {
    QString id;
    QString section;    // the id of its section
    QString title;      // one line; may be empty
    QString text;       // plain text
    QDateTime created;
    QDateTime modified;
    QJsonObject raw;

    QJsonObject toJson() const;
    static Note fromJson(const QJsonObject &object);
};

// One delete, kept so it can be taken back: a note, or a section with all of
// its notes. The positions put everything back where it was.
struct Deleted {
    bool wholeSection = false;
    Section section;        // of the note, or the deleted section itself
    int sectionIndex = 0;
    QList<Note> notes;
    QList<int> positions;

    QJsonObject toJson() const;
    static Deleted fromJson(const QJsonObject &object);
};

// The notes on disk: one JSON file that the window and the commands share.
// Every change reads the file, changes it and writes it back under a lock, so
// two of them changing it at once cannot lose a note.
class Store {
public:
    struct Data {
        QList<Section> sections;
        // In the order shown; the notes of all sections in one list.
        QList<Note> notes;
        // Newest last.
        QList<Deleted> trash;
        QJsonObject raw;

        int sectionIndex(const QString &id) const;
        int noteIndex(const QString &id) const;
        // By id, or else by name, whatever the case of the letters.
        int findSection(const QString &idOrName) const;
        int count(const QString &sectionId) const;
    };

    explicit Store(const QString &path = {});

    QString path() const { return m_path; }
    static QString defaultPath();

    // A missing file is an empty notebook. A file that cannot be read as one
    // is an error, and nothing is written over it.
    bool read(Data *data, QString *error) const;

    bool addSection(const QString &name, QString *id, QString *error);
    bool renameSection(const QString &id, const QString &name, QString *error);
    // The section goes with its notes; restore() brings all of it back.
    bool removeSection(const QString &id, QString *error);

    bool addNote(const QString &section, const QString &title, const QString &text, QString *id, QString *error);
    // A null pointer leaves that part as it is.
    bool editNote(const QString &id, const QString *title, const QString *text, const QString *section, QString *error);
    // Moves the note among the notes of its section, up (-1) or down (1).
    bool reorder(const QString &id, int by, QString *error);
    bool removeNote(const QString &id, QString *error);

    // Puts the last delete back. *id is the note, or the section.
    bool restore(QString *id, bool *wasSection, QString *error);

    static QString cleanTitle(const QString &title);
    static QString cleanText(const QString &text);
    // What a list shows for the note: its title, or else its first line.
    static QString heading(const Note &note);
    // The first line of the text that the heading does not already show.
    static QString preview(const Note &note);

    static constexpr int MaxTitle = 200;
    static constexpr int MaxTrash = 20;

private:
    bool change(const std::function<bool(Data &, QString *)> &apply, QString *error);
    bool write(const Data &data, QString *error) const;

    QString m_path;
};
