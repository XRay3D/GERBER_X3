/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_text.h"
#include "dxf_file.h"
#include "dxf_textutils.h"
#include "settings.h"
#include "tables/dxf_style.h"

#include <QFont>
#include <QtMath>

namespace Dxf {

void Text::parse(CodeData& code) {
    do {
        switch(code.code()) {
        case SubclassMarker       : break;
        case Thickness            : thickness = code; break;
        case FirstAlignmentPtX    : pt1.rx() = code; break;
        case FirstAlignmentPtY    : pt1.ry() = code; break;
        case FirstAlignmentPtZ    : zRange.add(code); break;
        case TextHeight           : textHeight = code; break;
        case Text_                : text = plainText(code.string()); break;
        case Rotation             : rotation = code; break;
        case RelativeScaleX       : widthFactor = code; break;
        case ObliqueAngle         : break;
        case TextStyleName        : textStyleName = code.string(); break;
        case TextGenerationFlags  : textGenerationFlag = code; break;
        case HorizontalJustType   : horizontalJustType = code; break;
        case VerticalJustType     : verticalJustType = code; break;
        case SecondAlignmentPointX: pt2.rx() = code; break;
        case SecondAlignmentPointY: pt2.ry() = code; break;
        case SecondAlignmentPointZ: break;
        case ExtrusionDirectionX  : break;
        case ExtrusionDirectionY  : break;
        case ExtrusionDirectionZ  : extrusionZ = code; break;
        default                   : Entity::parse(code);
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

Entity::Type Text::type() const { return Type::TEXT; }

QDebug operator<<(QDebug debug, const QFontMetricsF& fm) {
    return debug; // NOTE QDebug operator<<(QDebug debug, const QFontMetricsF& fm) {
    QDebugStateSaver saver{debug};
    debug.nospace() << u"FM("_s;
    debug.nospace() << u"\n\tascent: "_s << fm.ascent();
    debug.nospace() << u"\n\taverageCharWidth: "_s << fm.averageCharWidth();
    debug.nospace() << u"\n\tcapHeight: "_s << fm.capHeight();
    debug.nospace() << u"\n\tdescent: "_s << fm.descent();
    debug.nospace() << u"\n\theight: "_s << fm.height();
    debug.nospace() << u"\n\tleading: "_s << fm.leading();
    debug.nospace() << u"\n\tlineSpacing: "_s << fm.lineSpacing();
    debug.nospace() << u"\n\tlineWidth: "_s << fm.lineWidth();
    debug.nospace() << u"\n\tmaxWidth: "_s << fm.maxWidth();
    debug.nospace() << u"\n\tminLeftBearing: "_s << fm.minLeftBearing();
    debug.nospace() << u"\n\tminRightBearing: "_s << fm.minRightBearing();
    debug.nospace() << u"\n\toverlinePos: "_s << fm.overlinePos();
    debug.nospace() << u"\n\tstrikeOutPos: "_s << fm.strikeOutPos();
    debug.nospace() << u"\n\tunderlinePos: "_s << fm.underlinePos();
    debug.nospace() << u"\n\txHeight: "_s << fm.xHeight();
    debug.nospace() << ')';
    return debug;
}

DxfGo Text::toGo() const {
    double ascent{};
    double descent{};
    double scaleX{1};
    double scaleY{1};

    const SettingsData& settings = sp->file->settings();
    QFont font;
    QPointF offset;
    QSizeF size;
    if(sp->file->styles().contains(textStyleName)) {
        Style* style = sp->file->styles()[textStyleName];
        font = style->font;
        if(settings.overrideFonts) {
            font.setFamily(settings.defaultFont);
            font.setBold(settings.boldFont);
            font.setItalic(settings.italicFont);
        }
        QFontMetricsF fm{font};
        scaleX = scaleY = std::max(style->fixedTextHeight, textHeight) / fm.capHeight();
        ascent = fm.ascent();
        descent = fm.descent();
        size = fm.size(0, text);
    } else {
        font.setFamily(settings.defaultFont);
        font.setPointSize(100);
        if(settings.overrideFonts) {
            font.setBold(settings.boldFont);
            font.setItalic(settings.italicFont);
        }
        QFontMetricsF fm{font};
        scaleX = scaleY = textHeight / fm.capHeight();
        ascent = fm.ascent();
        descent = fm.descent();
        size = fm.size(0, text);
    }
    const double width = widthFactor > 0.0 ? widthFactor : 1.0;
    scaleX *= width;
    // qDebug(u"scale X %f Y %f"_s, scaleX, scaleY);
    switch(horizontalJustType) {
    case Left   : break;                                  // 0
    case Center : offset.rx() -= size.width() / 2; break; // 1
    case Right  : offset.rx() -= size.width(); break;     // 2
    case Aligned: break;                                  // 3, вписывается ниже
    case MiddleH:                                         // 4, середина и по ширине, и по высоте
        offset.rx() -= size.width() / 2;
        if(verticalJustType == Baseline) offset.ry() += (ascent - descent) / 2;
        break;
    case Fit: break; // 5, вписывается ниже
    }

    switch(verticalJustType) {
    case Baseline: break;                                        // 0, начало addText() — уже базовая линия
    case Bottom  : offset.ry() -= descent; break;                // 1
    case MiddleV : offset.ry() += (ascent - descent) / 2; break; // 2
    case Top     : offset.ry() += ascent; break;                      // 3
    }

    // Текст, растянутый между двумя точками, начинается в первой и идёт ко
    // второй. «Параллельно» тянет и высоту, «вписать» -- только ширину.
    double angle = rotation > 360 ? rotation * 0.01 : rotation;
    const bool stretched = horizontalJustType == Aligned || horizontalJustType == Fit;
    if(const QLineF base{pt1, pt2}; stretched && !base.isNull() && size.width() > 0.0) {
        scaleX = base.length() / size.width();
        if(horizontalJustType == Aligned) scaleY = scaleX / width;
        angle = qRadiansToDegrees(std::atan2(base.dy(), base.dx()));
    }

    if(textGenerationFlag & MirroredInX)
        scaleX = -scaleX;
    if(textGenerationFlag & MirroredInY)
        scaleY = -scaleY;

    QPainterPath path;
    path.addText(offset, font, text);

    // Вторая точка выравнивания значима только при нестандартном выравнивании
    // (не "слева по базовой линии"); иначе в качестве точки вставки берётся первая точка.
    const bool useSecond = !stretched && (horizontalJustType != Left || verticalJustType != Baseline);
    const QPointF anchor = useSecond ? pt2 : pt1;

    QTransform m;
    m.translate(anchor.x(), anchor.y());
    m.rotate(angle);
    m.scale(scaleX, -scaleY);

    return {id, {}, textFill(m.map(path))};
}

} // namespace Dxf

#include "moc_dxf_text.cpp"
