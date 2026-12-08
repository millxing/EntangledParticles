#include "plugin.hpp"
Plugin* pluginInstance;
void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelHosking);
	p->addModel(modelHoskingCV);
	p->addModel(modelHoskingMidi);
	p->addModel(modelSplineLab);
	p->addModel(modelImpulse);
	p->addModel(modelBounce);
	p->addModel(modelBounceView);
	p->addModel(modelQuantizz);
	p->addModel(modelQuantizzConvert);
	p->addModel(modelFourier);
	p->addModel(modelRipple);
	p->addModel(modelGrowl);
	p->addModel(modelLoupe);
}
