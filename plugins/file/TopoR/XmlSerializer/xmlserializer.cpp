#include "xmlserializer.h"

#include <QFile>

namespace Xml {

Serializer::Serializer(const QString& name)
    : fileName{name} {
    item->itemData[TreeItem::NameType] = u"Name (Type)"_s;
    item->itemData[TreeItem::Value] = u"Value"_s;
    item->itemData[TreeItem::IsAttr] = u"IsAttr"_s;
    item->itemData[TreeItem::FLine] = u"Line #"_s;

    load();
    return;

    QFile file{u"in.fst"_s};
    qWarning() << file.fileName();
    if(!file.open(QIODevice::WriteOnly)) {
        qWarning() << file.errorString();
        return;
    }

    QString text = doc.toString(4);
    text.replace(u"<![CDATA["_s, u""_s);
    text.replace(u"]]>"_s, u""_s);
    text.replace(u"&#xd;"_s, u"\x0D"_s);
    text.replace(u"&#xa;"_s, u"\x0A"_s);
    file.write(text.toUtf8());
}

bool Serializer::load() {
    outDoc = {};
    do {
        QFile file{fileName};
        if(!file.open(QIODevice::ReadOnly)) {
            qWarning() << file.errorString();
            break;
        }

        QDomDocument::ParseOptions options = QDomDocument::ParseOption::Default;
        auto result = doc.setContent(&file, options);

        if(!result) {
            qWarning() << result.errorMessage << result.errorLine << result.errorColumn;
            break;
        }

        file.close();
        return true;
    } while(false);
    return false;
}

QString Serializer::toString() const {
    QDomNode xmlNode = outDoc.createProcessingInstruction(u"xml"_s, uR"(version='1.0' encoding='UTF-8')"_s);
    outDoc.insertBefore(xmlNode, outDoc.firstChild());
    QString text = outDoc.toString(4);
    text.replace(u"<![CDATA["_s, u""_s);
    text.replace(u"]]>"_s, u""_s);
    text.replace(u"&#xd;"_s, u"\x0D"_s);
    text.replace(u"&#xa;"_s, u"\x0A"_s);
    return text;
}

bool Serializer::save() {
    if(QFile file{fileName}; file.open(QFile::WriteOnly)) {
        file.write(toString().toUtf8());
        return true;
    } else
        qWarning() << file.errorString();
    return false;
}

void Serializer::save(const QString& dir) {
    fileName = dir;
    save();
}

void Serializer::debugNode() const {
    QDomDocument outDoc{};
    outDoc.insertBefore(node.cloneNode(), outDoc.firstChild());
    QString text = outDoc.toString(4);
    text.replace(u"<![CDATA["_s, u""_s);
    text.replace(u"]]>"_s, u""_s);
    text.replace(u"&#xd;"_s, u"\x0D"_s);
    text.replace(u"&#xa;"_s, u"\x0A"_s);
    qInfo() << node.lineNumber() << '\n'
            << text.toUtf8().data();
}

} // namespace Xml
