#include "modules/NativeLdmModule.hpp"
#include "core/Config.hpp"

namespace capybara {

NativeLdmModule& NativeLdmModule::get() {
	static NativeLdmModule instance;
	return instance;
}

bool NativeLdmModule::isActive() const {
	return Settings::useTurboForceLdm();
}

} // namespace capybara
