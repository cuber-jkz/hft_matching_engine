#pragma once
#include <NeForce/core/typeinfo/type_traits.hpp>

namespace lob {

    /**
     * @brief 价格类型的整数约束
     * @tparam T 待约束类型，必须满足 is_integral_v<T>
     */
    template <typename T>
    concept IntegralPrice = neforce::is_integral_v<T>;

}

