#include "TemplateIndex.hpp"

#include <QBuffer>
#include <QDataStream>
#include <QRegularExpression>
#include <QStringConverter>
#include <QStringList>
#include <QUuid>

#include <algorithm>
#include <utility>

#include "Dxt1.hpp"

// The layout of everything in here was compared with lists that UDK 12791 has saved.

namespace {

const quint32 PACKAGE_TAG = 0x9E2A83C1;
const quint16 PACKAGE_VERSION = 868;
const quint16 OLDEST_VERSION = 767;    // Older ones have other headers
const qint32 ENGINE_VERSION = 12791;
const quint32 PACKAGE_FLAGS = 0x20000001;
const quint64 NAME_FLAGS = 0x0007001000000000;
const quint64 GROUP_FLAGS = 0x0007000400000000;
const quint64 ASSET_FLAGS = 0x000F000400000000;

const char* const METADATA_CLASS = "TemplateMapMetadata";
const char* const TEXTURE_CLASS = "Texture2D";
const char* const GROUP = "Thumbnails";    // The textures are in it
const char* const TITLES_SECTION = "[TemplateMapMetadata.DisplayNames]";
const int IMAGE_SIZE = 256;

// UE3 passes blue, green, red to its PNG encoder, so the colors of its PNGs are swapped
QImage swapped(const QImage& image) {
    return image.convertToFormat(QImage::Format_ARGB32).rgbSwapped();
}

// ---------- reading ----------

// All numbers and positions come from the file, so each of them can be wrong. Reading behind the end returns zeros, and
// isValid() is false from then on.
class Reader {
public:
    explicit Reader(const QByteArray& content) : mStream(content), mSize(content.size()) {
        mStream.setByteOrder(QDataStream::LittleEndian);
    }

    template <class T>
    T read() {
        T value{};
        mStream >> value;
        return value;
    }

    QByteArray bytes(qint64 size) {
        if (size < 0 || size > mSize - position()) {
            mStream.setStatus(QDataStream::ReadCorruptData);
            return {};
        }
        QByteArray value(size, Qt::Uninitialized);
        mStream.readRawData(value.data(), int(size));
        return value;
    }

    // With its size in front, including a zero at the end. A negative size is for UTF-16
    QString text() {
        const qint64 size = read<qint32>();
        if (size >= 0) {
            return QString::fromLatin1(bytes(size).chopped(size > 0 && isValid() ? 1 : 0));
        }
        QStringDecoder decoder(QStringDecoder::Utf16LE);
        return QString(decoder.decode(bytes(-2 * size))).chopped(isValid() ? 1 : 0);
    }

    // The number of elements that follow. Each of them has at least one byte
    qint32 count() {
        const qint32 value = read<qint32>();
        if (value < 0 || value > mSize - position()) {
            mStream.setStatus(QDataStream::ReadCorruptData);
            return 0;
        }
        return value;
    }

    void skip(qint64 size) { seek(position() + size); }

    void seek(qint64 position) {
        if (position < 0 || position > mSize || !mStream.device()->seek(position)) {
            mStream.setStatus(QDataStream::ReadCorruptData);
        }
    }

    qint64 position() const { return mStream.device()->pos(); }
    bool isValid() const { return mStream.status() == QDataStream::Ok; }

private:
    QDataStream mStream;
    qint64 mSize;
};

struct Export {
    qint32 objectClass = 0;
    qint32 outer = 0;
    QString name;
    qint32 position = 0;
};

class PackageReader {
public:
    explicit PackageReader(const QByteArray& content) : mReader(content) {}

    std::optional<QList<TemplateIndex::Entry>> read() {
        if (!readTables()) {
            return std::nullopt;
        }
        QList<TemplateIndex::Entry> entries;
        for (const Export& object : mExports) {
            if (className(object) == METADATA_CLASS) {
                entries.append({ object.name, thumbnail(readThumbnailReference(object)) });
            }
        }
        return mReader.isValid() ? std::make_optional(entries) : std::nullopt;
    }

private:
    bool readTables() {
        const auto tag = mReader.read<quint32>();
        const auto version = mReader.read<quint16>();
        mReader.skip(2 + 4);    // The licensee's version, and the size of the header
        if (tag != PACKAGE_TAG || version < OLDEST_VERSION) {
            return false;
        }
        mReader.text();    // A folder that is not used
        mReader.skip(4);    // Flags
        const qint32 nameCount = mReader.count();
        const auto namesAt = mReader.read<qint32>();
        const qint32 exportCount = mReader.count();
        const auto exportsAt = mReader.read<qint32>();
        const qint32 importCount = mReader.count();
        const auto importsAt = mReader.read<qint32>();
        mReader.skip(4 + 4 + 4 + 4);    // Dependencies and GUIDs
        const auto thumbnailsAt = mReader.read<qint32>();
        mReader.skip(16);    // GUID
        mReader.skip(12 * qint64(mReader.count()));    // Generations
        mReader.skip(4 + 4);    // Versions
        if (mReader.read<quint32>() != 0) {
            return false;    // Compressed
        }

        mReader.seek(namesAt);
        for (qint32 i = 0; i < nameCount && mReader.isValid(); ++i) {
            mNames.append(mReader.text());
            mReader.skip(8);    // Flags
        }
        mReader.seek(importsAt);
        for (qint32 i = 0; i < importCount && mReader.isValid(); ++i) {
            mReader.skip(8 + 8 + 4);    // The package of its class, its class, and its outer object
            mImports.append(name());
        }
        mReader.seek(exportsAt);
        for (qint32 i = 0; i < exportCount && mReader.isValid(); ++i) {
            Export object;
            object.objectClass = mReader.read<qint32>();
            mReader.skip(4);    // The parent of a class
            object.outer = mReader.read<qint32>();
            object.name = name();
            mReader.skip(4 + 8 + 4);    // Archetype, flags and size
            object.position = mReader.read<qint32>();
            mReader.skip(4);    // Flags
            mReader.skip(4 * qint64(mReader.count()));    // Network objects
            mReader.skip(16 + 4);    // GUID and flags of a package
            mExports.append(object);
        }
        if (thumbnailsAt > 0) {
            mReader.seek(thumbnailsAt);
            const qint32 count = mReader.count();
            for (qint32 i = 0; i < count && mReader.isValid(); ++i) {
                const QString objectClass = mReader.text();
                const QString path = mReader.text();
                const auto position = mReader.read<qint32>();
                if (objectClass == TEXTURE_CLASS) {
                    mThumbnails.insert(path.toLower(), position);
                }
            }
        }
        return mReader.isValid();
    }

    QString name() {
        const auto index = mReader.read<qint32>();
        const auto number = mReader.read<qint32>();
        const QString text = mNames.value(index);
        return number > 0 ? text + '_' + QString::number(number - 1) : text;
    }

    QString className(const Export& object) const {
        return object.objectClass < 0 ? mImports.value(-qint64(object.objectClass) - 1) : QString();
    }

    // Names of objects, such as Thumbnails.Midday
    QString pathOf(qint32 reference) const {
        QStringList path;
        while (reference > 0 && reference <= mExports.size() && path.size() < mExports.size()) {
            path.prepend(mExports[reference - 1].name);
            reference = mExports[reference - 1].outer;
        }
        return path.join('.');
    }

    // Which texture the metadata refers to. It has no other properties
    qint32 readThumbnailReference(const Export& object) {
        mReader.seek(object.position);
        mReader.skip(4);    // The index for networks
        if (name() != "Thumbnail" || name() != "ObjectProperty") {
            return 0;
        }
        mReader.skip(4 + 4);    // Size and array index
        return mReader.read<qint32>();
    }

    // UDK also saves a PNG of each texture for its Content Browser, which is easier to read than the texture itself
    QImage thumbnail(qint32 texture) {
        const qint32 position = mThumbnails.value(pathOf(texture).toLower());
        if (position <= 0) {
            return {};
        }
        mReader.seek(position);
        mReader.skip(4 + 4);    // Width and height
        const QImage image = QImage::fromData(mReader.bytes(mReader.read<qint32>()), "PNG");
        return image.isNull() ? QImage() : swapped(image).convertToFormat(QImage::Format_RGB32);
    }

    Reader mReader;
    QStringList mNames;
    QStringList mImports;
    QList<Export> mExports;
    QMap<QString, qint32> mThumbnails;    // Positions, by the path of their object in lower case
};

// ---------- writing ----------

class Writer {
public:
    template <class... T>
    void write(T... values) {
        QDataStream stream(&content, QIODevice::Append);
        stream.setByteOrder(QDataStream::LittleEndian);
        (stream << ... << values);
    }

    void text(const QString& text) {
        write(qint32(text.size() + 1));
        content.append(text.toLatin1()).append('\0');
    }

    qint32 position() const { return qint32(content.size()); }

    QByteArray content;
};

struct Object {
    qint32 objectClass;
    qint32 outer;
    QString name;
    quint64 flags;
    QByteArray body;
    QList<qint32> dependencies;
    QList<qint32> bulkPositions;    // Where the body needs the position in the file of what follows
};

class PackageWriter {
public:
    QByteArray write(const QList<TemplateIndex::Entry>& entries) {
        // UDK sorts names and objects, so this does as well
        for (const char* const name : { "ByteProperty", "BoolProperty", "Class", "Core", "Engine", "EPixelFormat", "Format", "Guid",
            "IntProperty", "LightingGuid", "MipGenSettings", "NeverStream", "None", "ObjectProperty", "OriginalSizeX", "OriginalSizeY",
            "Package", "PF_DXT1", "SizeX", "SizeY", "StructProperty", METADATA_CLASS, TEXTURE_CLASS, "TextureMipGenSettings",
            "Thumbnail", GROUP, "TMGS_NoMipmaps", "UnrealEd" }) {
            addName(name);
        }
        for (const TemplateIndex::Entry& entry : entries) {
            addName(entry.name);
        }
        mNames.sort(Qt::CaseInsensitive);

        const qint32 group = 1;
        mObjects.append({ PACKAGE, 0, GROUP, GROUP_FLAGS, groupBody(), {}, {} });
        qint32 texture = group + qint32(entries.size());
        for (const TemplateIndex::Entry& entry : entries) {
            const qint32 thumbnail = entry.image.isNull() ? 0 : ++texture;
            mObjects.append({ METADATA, 0, entry.name, ASSET_FLAGS, metadataBody(thumbnail),
                thumbnail ? QList<qint32>{ thumbnail } : QList<qint32>(), {} });
        }
        for (const TemplateIndex::Entry& entry : entries) {
            if (!entry.image.isNull()) {
                const QImage image = prepare(entry.image);
                mObjects.append(textureObject(entry.name, group, image));
                mThumbnails.append({ QString(GROUP) + '.' + entry.name, image });
            }
        }
        return package();
    }

private:
    enum Import { PACKAGE = -1, TEXTURE = -2, METADATA = -3, CORE = -4, ENGINE = -5, UNREAL_ED = -6 };

    // A name such as Map_12 is the text Map and the number 13
    static std::pair<QString, qint32> split(const QString& name) {
        static const QRegularExpression pattern("^(.+)_(0|[1-9][0-9]{0,8})$");
        const QRegularExpressionMatch match = pattern.match(name);
        return match.hasMatch() ? std::make_pair(match.captured(1), match.captured(2).toInt() + 1) : std::make_pair(name, 0);
    }

    void addName(const QString& name) {
        const QString text = split(name).first;
        if (!mNames.contains(text, Qt::CaseInsensitive)) {
            mNames.append(text);
        }
    }

    void name(Writer& out, const QString& name) const {
        const std::pair<QString, qint32> parts = split(name);
        const auto isSame = [&parts](const QString& other) { return other.compare(parts.first, Qt::CaseInsensitive) == 0; };
        out.write(qint32(std::find_if(mNames.begin(), mNames.end(), isSame) - mNames.begin()), parts.second);
    }

    // ---------- properties ----------

    void property(Writer& out, const char* label, const char* type, qint32 size) const {
        name(out, label);
        name(out, type);
        out.write(size, qint32(0));    // The second one is for arrays
    }

    void integer(Writer& out, const char* label, qint32 value) const {
        property(out, label, "IntProperty", 4);
        out.write(value);
    }

    void enumeration(Writer& out, const char* label, const char* type, const char* value) const {
        property(out, label, "ByteProperty", 8);
        name(out, type);
        name(out, value);
    }

    // ---------- objects ----------

    // The index for networks is the object's own. Objects are added in their final order
    Writer body() const {
        Writer out;
        out.write(qint32(mObjects.size()));
        return out;
    }

    QByteArray groupBody() const {
        Writer out = body();
        name(out, "None");
        return out.content;
    }

    QByteArray metadataBody(qint32 texture) const {
        Writer out = body();
        if (texture) {
            property(out, "Thumbnail", "ObjectProperty", 4);
            out.write(texture);
        }
        name(out, "None");
        return out.content;
    }

    // UDK makes the smaller sizes of a texture from its largest one. Thumbnails do not need any, like those of UDK's own maps
    Object textureObject(const QString& label, qint32 group, const QImage& image) const {
        Object texture{ TEXTURE, group, label, ASSET_FLAGS, {}, {}, {} };
        Writer out = body();
        integer(out, "SizeX", image.width());
        integer(out, "SizeY", image.height());
        integer(out, "OriginalSizeX", image.width());
        integer(out, "OriginalSizeY", image.height());
        enumeration(out, "Format", "EPixelFormat", "PF_DXT1");
        property(out, "NeverStream", "BoolProperty", 0);
        out.write(quint8(1));
        enumeration(out, "MipGenSettings", "TextureMipGenSettings", "TMGS_NoMipmaps");
        property(out, "LightingGuid", "StructProperty", 16);
        name(out, "Guid");
        out.content.append(QUuid::createUuid().toRfc4122());
        name(out, "None");

        const auto bulk = [&out, &texture](const QByteArray& data) {
            out.write(quint32(0), qint32(data.size()), qint32(data.size()));
            texture.bulkPositions.append(out.position());
            out.write(qint32(0));
            out.content.append(data);
        };
        bulk({});    // The file that was imported
        out.write(qint32(1));    // One size
        bulk(compressDxt1(image));
        out.write(qint32(image.width()), qint32(image.height()));
        out.content.append(16, '\0');    // GUID of a texture cache
        out.write(qint32(0), qint32(0), qint32(0));    // For mobile devices
        bulk({});
        out.write(qint32(0));
        texture.body = out.content;
        return texture;
    }

    static QImage prepare(const QImage& image) {
        const int side = std::min(image.width(), image.height());
        return image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side)
            .scaled(IMAGE_SIZE, IMAGE_SIZE, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_RGB32);
    }

    // ---------- file ----------

    Writer header(qint32 size, qint32 names, qint32 imports, qint32 exports, qint32 depends, qint32 guids, qint32 thumbnails) const {
        Writer out;
        out.write(PACKAGE_TAG, PACKAGE_VERSION, quint16(0), size);
        out.text("None");
        out.write(PACKAGE_FLAGS, qint32(mNames.size()), names, qint32(mObjects.size()), exports, qint32(IMPORT_COUNT), imports);
        out.write(depends, guids, qint32(0), qint32(0), thumbnails);
        out.content.append(mGuid);
        out.write(qint32(1), qint32(mObjects.size()), qint32(mNames.size()), qint32(mObjects.size()));    // One generation
        out.write(ENGINE_VERSION, qint32(0));
        out.write(quint32(0), qint32(0));    // Not compressed
        out.content.append(mGuid.first(4));
        out.write(qint32(0), qint32(0));    // No other packages to cook, and no textures of a cooked package
        return out;
    }

    void writeImports(Writer& out) const {
        const auto import = [this, &out](const char* objectClass, qint32 outer, const char* label) {
            name(out, "Core");
            name(out, objectClass);
            out.write(outer);
            name(out, label);
        };
        import("Class", CORE, "Package");
        import("Class", ENGINE, TEXTURE_CLASS);
        import("Class", UNREAL_ED, METADATA_CLASS);
        import("Package", 0, "Core");
        import("Package", 0, "Engine");
        import("Package", 0, "UnrealEd");
    }

    void writeThumbnails(Writer& out, qint32& table) const {
        QList<qint32> positions;
        for (const auto& thumbnail : mThumbnails) {
            QByteArray png;
            QBuffer buffer(&png);
            swapped(thumbnail.second).save(&buffer, "PNG");
            positions.append(out.position());
            out.write(qint32(thumbnail.second.width()), qint32(thumbnail.second.height()), qint32(png.size()));
            out.content.append(png);
        }
        table = out.position();
        out.write(qint32(positions.size()));
        for (qsizetype i = 0; i < positions.size(); ++i) {
            out.text(TEXTURE_CLASS);
            out.text(mThumbnails[i].first);
            out.write(positions[i]);
        }
    }

    QByteArray package() const {
        Writer out = header(0, 0, 0, 0, 0, 0, 0);    // To be replaced once the positions are known
        const qint32 names = out.position();
        for (const QString& name : mNames) {
            out.text(name);
            out.write(NAME_FLAGS);
        }
        const qint32 imports = out.position();
        writeImports(out);

        const qint32 exports = out.position();
        out.content.append(EXPORT_SIZE * mObjects.size(), '\0');
        const qint32 depends = out.position();
        for (const Object& object : mObjects) {
            out.write(qint32(object.dependencies.size()));
            for (const qint32 dependency : object.dependencies) {
                out.write(dependency);
            }
        }
        const qint32 guids = out.position();
        qint32 thumbnails = 0;
        writeThumbnails(out, thumbnails);

        const qint32 size = out.position();
        Writer table;
        for (const Object& object : mObjects) {
            table.write(object.objectClass, qint32(0), object.outer);
            name(table, object.name);
            table.write(qint32(0), object.flags, qint32(object.body.size()), out.position());
            table.content.append(4 + 4 + 16 + 4, '\0');    // Flags, network objects, and the GUID and flags of a package
            const qint32 start = out.position();
            out.content.append(object.body);
            for (const qint32 position : object.bulkPositions) {
                Writer target;
                target.write(start + position + 4);
                out.content.replace(start + position, 4, target.content);
            }
        }
        out.content.replace(exports, table.content.size(), table.content);
        const QByteArray start = header(size, names, imports, exports, depends, guids, thumbnails).content;
        return out.content.replace(0, start.size(), start);
    }

    static constexpr int IMPORT_COUNT = 6;
    static constexpr int EXPORT_SIZE = 68;

    QStringList mNames;
    QList<Object> mObjects;
    QList<std::pair<QString, QImage>> mThumbnails;    // By the path of their object
    QByteArray mGuid = QUuid::createUuid().toRfc4122();
};

}

std::optional<QList<TemplateIndex::Entry>> TemplateIndex::readPackage(const QByteArray& content) {
    return PackageReader(content).read();
}

QByteArray TemplateIndex::writePackage(QList<Entry> entries) {
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    return PackageWriter().write(entries);
}

// UDK saves these files as UTF-16, but also reads others.
QMap<QString, QString> TemplateIndex::readTitles(const QByteArray& content) {
    const auto encoding = QStringConverter::encodingForData(content).value_or(QStringConverter::Latin1);
    QStringDecoder decoder(encoding);
    const QString text = decoder.decode(content);

    QMap<QString, QString> titles;
    bool isInSection = false;
    for (const QString& line : text.split('\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith('[')) {
            isInSection = trimmed.compare(TITLES_SECTION, Qt::CaseInsensitive) == 0;
        }
        else if (const qsizetype separator = trimmed.indexOf('='); isInSection && separator > 0) {
            titles.insert(trimmed.first(separator).trimmed().toLower(), trimmed.sliced(separator + 1).trimmed());
        }
    }
    return titles;
}

QByteArray TemplateIndex::writeTitles(const QMap<QString, QString>& titles) {
    QString text = QString(TITLES_SECTION) + "\r\n";
    for (auto title = titles.begin(); title != titles.end(); ++title) {
        text += title.key() + '=' + title.value() + "\r\n";
    }
    QStringEncoder encoder(QStringEncoder::Utf16LE, QStringEncoder::Flag::WriteBom);
    return encoder.encode(text);
}
