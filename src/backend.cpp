#include "backend.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <cmath>

namespace {
const double MinZoom = 0.7, MaxZoom = 2.5;
}

Backend::Backend(const QString &path, QObject *parent) : QObject(parent), m_store(path) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(60);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_debounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] { m_debounce.start(); });
    connect(&m_debounce, &QTimer::timeout, this, &Backend::reload);

    QDir().mkpath(QFileInfo(m_store.path()).absolutePath());

    // Settings are not notes: they live in the config folder. With a notes
    // file of its own (a test), the settings stay beside it.
    m_settingsPath = path.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/notebook/settings.ini"
        : QFileInfo(path).absolutePath() + "/settings.ini";
    const double zoom = QSettings(m_settingsPath, QSettings::IniFormat).value("zoom", 1.0).toDouble();
    m_zoom = std::isfinite(zoom) ? qBound(MinZoom, zoom, MaxZoom) : 1.0;
    const QSettings settings(m_settingsPath, QSettings::IniFormat);
    m_sectionsShown = settings.value("sectionsShown", true).toBool();
    m_notesShown = settings.value("notesShown", true).toBool();

    reload();
}

void Backend::setZoom(double zoom) {
    // In whole tenths, so ten steps up and ten down end where they began.
    zoom = qBound(MinZoom, std::round(zoom * 10.0) / 10.0, MaxZoom);
    if (qFuzzyCompare(zoom, m_zoom))
        return;
    m_zoom = zoom;
    QSettings(m_settingsPath, QSettings::IniFormat).setValue("zoom", m_zoom);
    emit zoomChanged();
}

void Backend::setSectionsShown(bool shown) {
    if (shown == m_sectionsShown)
        return;
    m_sectionsShown = shown;
    QSettings(m_settingsPath, QSettings::IniFormat).setValue("sectionsShown", shown);
    emit panesChanged();
}

void Backend::setNotesShown(bool shown) {
    if (shown == m_notesShown)
        return;
    m_notesShown = shown;
    QSettings(m_settingsPath, QSettings::IniFormat).setValue("notesShown", shown);
    emit panesChanged();
}

// A save replaces the file, which drops it from the watch; the folder stays
// watched, and the file is added again after every change.
void Backend::watch() {
    const QString folder = QFileInfo(m_store.path()).absolutePath();
    if (!m_watcher.directories().contains(folder) && QFileInfo::exists(folder))
        m_watcher.addPath(folder);
    if (!m_watcher.files().contains(m_store.path()) && QFileInfo::exists(m_store.path()))
        m_watcher.addPath(m_store.path());
}

void Backend::setSection(const QString &id) {
    if (id == m_section)
        return;
    m_section = id;
    reload();
}

void Backend::setQuery(const QString &query) {
    if (query == m_query)
        return;
    m_query = query;
    reload();
}

void Backend::reload() {
    watch();

    QString error;
    const bool ok = m_store.read(&m_data, &error);
    if (m_data.sectionIndex(m_section) < 0)
        m_section = m_data.sections.isEmpty() ? QString() : m_data.sections.first().id;

    QVariantList sections;
    for (const Section &section : m_data.sections) {
        QVariantMap map;
        map["id"] = section.id;
        map["name"] = section.name;
        map["count"] = m_data.count(section.id);
        sections.append(map);
    }

    const QString query = m_query.trimmed();
    QVariantList notes;
    for (const Note &note : m_data.notes) {
        if (query.isEmpty() ? note.section != m_section
                            : !note.title.contains(query, Qt::CaseInsensitive)
                                  && !note.text.contains(query, Qt::CaseInsensitive))
            continue;
        QVariantMap map;
        map["id"] = note.id;
        map["section"] = note.section;
        map["sectionName"] = m_data.sections.value(m_data.sectionIndex(note.section)).name;
        map["heading"] = Store::heading(note);
        map["preview"] = Store::preview(note);
        map["modified"] = note.modified.isValid() ? double(note.modified.toMSecsSinceEpoch()) : 0.0;
        notes.append(map);
    }

    m_sections = sections;
    m_notes = notes;
    m_problem = ok ? QString() : error;
    emit changed();
}

void Backend::finish(bool ok, const QString &error) {
    reload();
    if (!ok && m_problem.isEmpty()) {
        m_problem = error;
        emit changed();
    }
}

bool Backend::has(const QString &id) const {
    return m_data.noteIndex(id) >= 0;
}

QVariantMap Backend::note(const QString &id) const {
    QVariantMap map;
    const int index = m_data.noteIndex(id);
    if (index < 0)
        return map;
    const Note &note = m_data.notes[index];
    map["id"] = note.id;
    map["section"] = note.section;
    map["title"] = note.title;
    map["text"] = note.text;
    return map;
}

QString Backend::addSection(const QString &name) {
    QString id, error;
    const bool ok = m_store.addSection(name, &id, &error);
    if (ok)
        m_section = id;
    finish(ok, error);
    return id;
}

void Backend::renameSection(const QString &id, const QString &name) {
    QString error;
    finish(m_store.renameSection(id, name, &error), error);
}

void Backend::removeSection(const QString &id) {
    QString error;
    finish(m_store.removeSection(id, &error), error);
}

QString Backend::addNote(const QString &title) {
    QString id, error;
    if (m_section.isEmpty()) {
        QString section;
        if (!m_store.addSection(tr("Notes"), &section, &error)) {
            finish(false, error);
            return QString();
        }
        m_section = section;
    }
    finish(m_store.addNote(m_section, title, QString(), &id, &error), error);
    return id;
}

void Backend::save(const QString &id, const QString &title, const QString &text) {
    QString error;
    finish(m_store.editNote(id, &title, &text, nullptr, &error), error);
}

void Backend::reorder(const QString &id, int by) {
    QString error;
    finish(m_store.reorder(id, by, &error), error);
}

void Backend::removeNote(const QString &id) {
    QString error;
    finish(m_store.removeNote(id, &error), error);
}

QString Backend::restore() {
    QString id, error;
    bool wasSection = false;
    const bool ok = m_store.restore(&id, &wasSection, &error);
    if (ok) {
        Store::Data data;
        m_store.read(&data, nullptr);
        const int index = data.noteIndex(id);
        m_section = wasSection || index < 0 ? id : data.notes[index].section;
        m_query.clear();
    }
    finish(ok, error);
    return ok && !wasSection ? id : QString();
}
