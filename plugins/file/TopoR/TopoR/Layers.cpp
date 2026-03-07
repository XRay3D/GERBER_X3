#include "Layers.h"

#if LAYERS
/*****************************************************************
 * Здесь находятся функции для работы с элементами класса Layer. *
 * Они не являются частью формата TopoR PCB.                     *
 * ***************************************************************/
namespace TopoR {

bool Layers::LayerStackUpContains(LayerRef lref) const {
    return r::find(StackUpLayers, lref.name, &Layer::name) != StackUpLayers.cend();
}

bool Layers::LayerUnStackContain(LayerRef lref) const {
    return r::find(UnStackLayers, lref.name, &Layer::name) != UnStackLayers.cend();
}


} // namespace TopoR

#endif
