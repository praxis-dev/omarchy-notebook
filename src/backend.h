#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "store.h"

// The notebook as the window sees it: read from the shared file, and read
// again whenever a command changes that file.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList sections READ sections NOTIFY changed)
    Q_PROPERTY(QVariantList notes READ notes NOTIFY changed)
    Q_PROPERTY(QString section READ section WRITE setSection NOTIFY changed)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY changed)
    Q_PROPERTY(int noteCount READ noteCount NOTIFY changed)
    Q_PROPERTY(bool canRestore READ canRestore NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(double zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    Q_PROPERTY(bool sectionsShown READ sectionsShown WRITE setSectionsShown NOTIFY panesChanged)
    Q_PROPERTY(bool notesShown READ notesShown WRITE setNotesShown NOTIFY panesChanged)

public:
    explicit Backend(const QString &path = {}, QObject *parent = nullptr);

    // Each a map of id, name and count.
    QVariantList sections() const { return m_sections; }
    // The notes of the open section, or with a query the notes of every
    // section that hold it. Each a map of id, section, sectionName, heading,
    // preview and modified (milliseconds).
    QVariantList notes() const { return m_notes; }
    QString section() const { return m_section; }
    void setSection(const QString &id);
    QString query() const { return m_query; }
    void setQuery(const QString &query);
    int noteCount() const { return m_data.notes.size(); }
    bool canRestore() const { return !m_data.trash.isEmpty(); }
    QString problem() const { return m_problem; }
    // The scale of the window, kept between runs: 1 is the normal size.
    double zoom() const { return m_zoom; }
    void setZoom(double zoom);
    // Which of the two lists beside the note are open; kept between runs.
    bool sectionsShown() const { return m_sectionsShown; }
    void setSectionsShown(bool shown);
    bool notesShown() const { return m_notesShown; }
    void setNotesShown(bool shown);

    Q_INVOKABLE bool has(const QString &id) const;
    // id, section, title and text; empty when there is no such note.
    Q_INVOKABLE QVariantMap note(const QString &id) const;

    Q_INVOKABLE QString addSection(const QString &name);
    Q_INVOKABLE void renameSection(const QString &id, const QString &name);
    Q_INVOKABLE void removeSection(const QString &id);
    // In the open section; the first note makes a section if there is none.
    Q_INVOKABLE QString addNote(const QString &title);
    Q_INVOKABLE void save(const QString &id, const QString &title, const QString &text);
    Q_INVOKABLE void reorder(const QString &id, int by);
    Q_INVOKABLE void removeNote(const QString &id);
    // Opens the section of what came back; returns the note, if it was one.
    Q_INVOKABLE QString restore();
    Q_INVOKABLE void reload();

signals:
    void changed();
    void zoomChanged();
    void panesChanged();

private:
    void finish(bool ok, const QString &error);
    void watch();

    Store m_store;
    Store::Data m_data;
    QVariantList m_sections, m_notes;
    QString m_section, m_query, m_problem;
    QString m_settingsPath;
    double m_zoom = 1.0;
    bool m_sectionsShown = true, m_notesShown = true;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
