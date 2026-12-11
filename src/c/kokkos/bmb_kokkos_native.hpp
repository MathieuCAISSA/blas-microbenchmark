/* Kokkos Kernels' own kernels where its TPL would take the call (#380):
 * each bmb_kk function is the KokkosBlas one it is named after, the same
 * internal view types, early returns and dispatch class, but with the
 * class's tpl_spec_avail set to false, as KokkosBlas's own gemv does for
 * the calls its TPL cannot take. KokkosBlas::Impl is not Kokkos Kernels'
 * public interface: configure compiles this header against the Kokkos
 * Kernels it found, and defines BMB_KOKKOS_IMPL where it compiles. */
#ifndef BMB_KOKKOS_NATIVE_HPP
#define BMB_KOKKOS_NATIVE_HPP

#include <cctype>
#include <cstdint>
#include <type_traits>

#include <Kokkos_Core.hpp>
#include <KokkosBlas1_axpby.hpp>
#include <KokkosBlas1_dot.hpp>
#include <KokkosBlas1_iamax.hpp>
#include <KokkosBlas1_nrm1.hpp>
#include <KokkosBlas1_nrm2.hpp>
#include <KokkosBlas1_rot.hpp>
#include <KokkosBlas1_scal.hpp>
#include <KokkosBlas1_swap.hpp>
#include <KokkosBlas2_gemv.hpp>
#include <KokkosBlas2_ger.hpp>
#include <KokkosBlas2_syr.hpp>
#include <KokkosBlas2_syr2.hpp>
#include <KokkosBlas3_gemm.hpp>
#include <KokkosBlas3_trmm.hpp>
#include <KokkosBlas3_trsm.hpp>

namespace bmb_kk {

using Space = Kokkos::DefaultHostExecutionSpace;
using Unmanaged = Kokkos::MemoryTraits<Kokkos::Unmanaged>;

namespace KI = KokkosBlas::Impl;
template <typename V>
using Unified = typename KokkosKernels::Impl::GetUnifiedLayout<V>::array_layout;
template <typename V, typename L>
using Preferring = typename KokkosKernels::Impl::GetUnifiedLayoutPreferring<V, L>::array_layout;
template <typename T, typename L>
using Internal = Kokkos::View<T, L, Space, Unmanaged>;
template <typename V>
using Traits = KokkosKernels::Details::InnerProductSpaceTraits<typename V::non_const_value_type>;

template <class XV, class YV>
typename Traits<XV>::dot_type dot(const Space &space, const XV &x, const YV &y)
{
    using XI = Internal<typename XV::const_value_type *, Unified<XV>>;
    using YI = Internal<typename YV::const_value_type *, Unified<YV>>;
    using dot_type = typename Traits<XV>::dot_type;
    using RI = Kokkos::View<dot_type, KokkosKernels::default_layout, Kokkos::HostSpace, Unmanaged>;
    dot_type result{};

    KI::Dot<Space, RI, XI, YI, XI::rank, YI::rank, false, KI::dot_eti_spec_avail<Space, RI, XI, YI>::value>::dot(
        space, RI(&result), XI(x), YI(y));
    space.fence();
    return result;
}

template <class XV>
typename Traits<XV>::mag_type nrm1(const Space &space, const XV &x)
{
    using XI = Internal<typename XV::const_value_type *, Unified<XV>>;
    using mag_type = typename Traits<XV>::mag_type;
    using RI = Kokkos::View<mag_type, KokkosKernels::default_layout, Kokkos::HostSpace, Unmanaged>;
    mag_type result;

    KI::Nrm1<Space, RI, XI, XI::rank, false, KI::nrm1_eti_spec_avail<Space, RI, XI>::value>::nrm1(space, RI(&result),
                                                                                          XI(x));
    space.fence();
    return result;
}

template <class XV>
typename Traits<XV>::mag_type nrm2(const Space &space, const XV &x)
{
    using XI = Internal<typename XV::const_value_type *, Unified<XV>>;
    using layout_t = typename XI::array_layout;
    using mag_type = typename Traits<XV>::mag_type;
    using RI = Kokkos::View<mag_type, layout_t, Kokkos::HostSpace, Unmanaged>;
    mag_type result;

    KI::Nrm2<Space, RI, XI, XI::rank, false, KI::nrm2_eti_spec_avail<Space, RI, XI>::value>::nrm2(
        space, RI(&result, layout_t()), XI(x), true);
    space.fence();
    return result;
}

template <class AV, class XV, class BV, class YV>
void axpby(const Space &space, const AV &a, const XV &x, const BV &b, const YV &y)
{
    using L = Unified<XV>;
    using XI = Internal<typename XV::const_data_type, L>;
    using YI = Internal<typename YV::non_const_data_type, Preferring<YV, L>>;
    using AI = typename KI::UnifiedAxpbyCoeff<AV, typename XV::non_const_value_type, L>::type;
    using BI = typename KI::UnifiedAxpbyCoeff<BV, typename YV::non_const_value_type, L>::type;

    KI::Axpby<Space, AI, XI, BI, YI, YI::rank, false, KI::axpby_eti_spec_avail<Space, AI, XI, BI, YI>::value>::axpby(
        space, KI::unifyAxpbyCoeff<AI>(a), XI(x), KI::unifyAxpbyCoeff<BI>(b), YI(y));
}

template <class RV, class AV, class XV>
void scal(const Space &space, const RV &r, const AV &a, const XV &x)
{
    using RL = Unified<RV>;
    using XL = Preferring<XV, RL>;
    using RI = Internal<typename RV::non_const_data_type, RL>;
    using XI = Internal<typename XV::const_data_type, XL>;
    using AI = typename KI::UnifiedScalCoeff<Space, AV, typename XI::non_const_value_type, XL>::type;

    KI::Scal<Space, RI, AI, XI, XI::rank, false, KI::scal_eti_spec_avail<Space, RI, AI, XI>::value>::scal(
        space, RI(r), KI::unifyScalCoeff<AI>(a), XI(x));
}

template <class XV, class YV>
void swap(const Space &space, const XV &x, const YV &y)
{
    using XI = Internal<typename XV::non_const_value_type *, Unified<XV>>;
    using YI = Internal<typename YV::non_const_value_type *, Unified<YV>>;

    if (x.extent(0) != 0) {
        KI::Swap<Space, XI, YI, false, KI::swap_eti_spec_avail<Space, XI, YI>::value>::swap(space, XI(x), YI(y));
    }
}

template <class XV>
typename XV::size_type iamax(const Space &space, const XV &x)
{
    using index_type = std::conditional_t<sizeof(typename XV::size_type) == sizeof(std::int64_t), std::int64_t, int>;
    using XI = Internal<typename XV::const_value_type *, Unified<XV>>;
    using layout_t = typename XI::array_layout;
    using RI = Kokkos::View<index_type, layout_t, Kokkos::HostSpace, Unmanaged>;
    index_type result;

    KI::Iamax<Space, RI, XI, XI::rank, false, KI::iamax_eti_spec_avail<Space, RI, XI>::value>::iamax(
        space, RI(&result, layout_t()), XI(x));
    space.fence();
    return static_cast<typename XV::size_type>(result);
}

template <class VV, class MV, class SV>
void rot(const Space &space, const VV &x, const VV &y, const MV &c, const SV &s)
{
    using VI = Internal<typename VV::non_const_value_type *, Unified<VV>>;
    using MI = Internal<typename MV::non_const_value_type, Unified<SV>>;
    using SI = Internal<typename SV::non_const_value_type, Unified<SV>>;

    KI::Rot<Space, VI, MI, SI, false, KI::rot_eti_spec_avail<Space, VI, MI, SI>::value>::rot(space, VI(x), VI(y),
                                                                                            MI(c), SI(s));
}

template <class AV, class XV, class YV>
void gemv(const Space &space, const char trans[], typename AV::const_value_type &alpha, const AV &a, const XV &x,
          typename YV::const_value_type &beta, const YV &y)
{
    using L = typename AV::array_layout;
    using AI = Internal<typename AV::const_value_type **, L>;
    using XI = Internal<typename XV::const_value_type *, Preferring<XV, L>>;
    using YI = Internal<typename YV::non_const_value_type *, Preferring<YV, L>>;

    KI::GEMV<Space, AI, XI, YI, false, KI::gemv_eti_spec_avail<Space, AI, XI, YI>::value>::gemv(
        space, trans, alpha, AI(a), XI(x), beta, YI(y));
}

template <class XV, class YV, class AV>
void ger(const Space &space, const char trans[], typename AV::const_value_type &alpha, const XV &x, const YV &y,
         const AV &a)
{
    using L = typename AV::array_layout;
    using XI = Internal<typename XV::const_value_type *, Preferring<XV, L>>;
    using YI = Internal<typename YV::const_value_type *, Preferring<YV, L>>;
    using AI = Internal<typename AV::non_const_value_type **, L>;

    if (a.extent(0) == 0 || a.extent(1) == 0) { /* GCOVR_EXCL_BR_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
        return; /* GCOVR_EXCL_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
    }
    KI::GER<Space, XI, YI, AI, false, KI::ger_eti_spec_avail<Space, XI, YI, AI>::value>::ger(space, trans, alpha,
                                                                                            XI(x), YI(y), AI(a));
}

template <class XV, class AV>
void syr(const Space &space, const char trans[], const char uplo[], typename AV::const_value_type &alpha,
         const XV &x, const AV &a)
{
    using L = typename AV::array_layout;
    using XI = Internal<typename XV::const_value_type *, Preferring<XV, L>>;
    using AI = Internal<typename AV::non_const_value_type **, L>;

    if (a.extent(0) == 0 || a.extent(1) == 0) { /* GCOVR_EXCL_BR_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
        return; /* GCOVR_EXCL_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
    }
    KI::SYR<Space, XI, AI, false, KI::syr_eti_spec_avail<Space, XI, AI>::value>::syr(space, trans, uplo, alpha,
                                                                                   XI(x), AI(a));
}

template <class XV, class YV, class AV>
void syr2(const Space &space, const char trans[], const char uplo[], typename AV::const_value_type &alpha,
          const XV &x, const YV &y, const AV &a)
{
    using L = typename AV::array_layout;
    using XI = Internal<typename XV::const_value_type *, Preferring<XV, L>>;
    using YI = Internal<typename YV::const_value_type *, Preferring<YV, L>>;
    using AI = Internal<typename AV::non_const_value_type **, L>;

    if (a.extent(0) == 0 || a.extent(1) == 0) { /* GCOVR_EXCL_BR_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
        return; /* GCOVR_EXCL_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
    }
    KI::SYR2<Space, XI, YI, AI, false, KI::syr2_eti_spec_avail<Space, XI, YI, AI>::value>::syr2(
        space, trans, uplo, alpha, XI(x), YI(y), AI(a));
}

/* KokkosBlas::gemm scales C alone where alpha is 0 or K is, and takes a
 * GEMV for one column of B and C: so does this one, through the two
 * above. That column taken as a contiguous vector, only where it is one:
 * KokkosBlas::gemm takes it so in a padded row-major matrix too, whose
 * column's elements are ld apart, and gets it wrong
 * (kokkos/kokkos-kernels#3442, reported from here, #413); a padded column
 * goes through GEMM, the fix suggested there. */
template <class AV, class BV, class CV>
void gemm(const Space &space, const char transA[], const char transB[], typename AV::const_value_type &alpha,
          const AV &a, const BV &b, typename CV::const_value_type &beta, const CV &c)
{
    using AI = Internal<typename AV::const_value_type **, typename AV::array_layout>;
    using BI = Internal<typename BV::const_value_type **, typename BV::array_layout>;
    using CI = Internal<typename CV::non_const_value_type **, typename CV::array_layout>;

    if (c.extent(0) == 0 || c.extent(1) == 0) { /* GCOVR_EXCL_BR_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
        return; /* GCOVR_EXCL_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
    }
    if (a.extent(1) == 0 || alpha == KokkosKernels::ArithTraits<typename AV::non_const_value_type>::zero()) {
        scal(space, c, beta, c);
        return;
    }
    if (std::tolower(transA[0]) == 'n' && std::tolower(transB[0]) == 'n' && b.extent(1) == 1 &&
        b.span_is_contiguous() && c.span_is_contiguous()) { /* GCOVR_EXCL_BR_LINE: B contiguous and C not, which no benchmark passes: --ld-pad pads both */
        using BVec = Kokkos::View<typename BV::value_type *, typename BV::array_layout, Space, Unmanaged>;
        using CVec = Kokkos::View<typename CV::value_type *, typename CV::array_layout, Space, Unmanaged>;

        gemv(space, "N", alpha, a, BVec(b.data(), b.extent(0)), beta, CVec(c.data(), c.extent(0)));
        return;
    }
    KI::GEMM<Space, AI, BI, CI, false, KI::gemm_eti_spec_avail<Space, AI, BI, CI>::value>::gemm(
        space, transA, transB, alpha, AI(a), BI(b), beta, CI(c));
}

template <class AV, class BV>
void trmm(const Space &space, const char side[], const char uplo[], const char trans[], const char diag[],
          typename BV::const_value_type &alpha, const AV &a, const BV &b)
{
    using AI = Internal<typename AV::const_value_type **, typename AV::array_layout>;
    using BI = Internal<typename BV::non_const_value_type **, typename BV::array_layout>;

    if (a.extent(0) == 0 || a.extent(1) == 0 || b.extent(0) == 0 || b.extent(1) == 0) { /* GCOVR_EXCL_BR_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
        return; /* GCOVR_EXCL_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
    }
    KI::TRMM<Space, AI, BI, false, KI::trmm_eti_spec_avail<Space, AI, BI>::value>::trmm(space, side, uplo, trans,
                                                                                      diag, alpha, AI(a), BI(b));
}

template <class AV, class BV>
void trsm(const Space &space, const char side[], const char uplo[], const char trans[], const char diag[],
          typename BV::const_value_type &alpha, const AV &a, const BV &b)
{
    using AI = Internal<typename AV::const_value_type **, typename AV::array_layout>;
    using BI = Internal<typename BV::non_const_value_type **, typename BV::array_layout>;

    if (a.extent(0) == 0 || a.extent(1) == 0 || b.extent(0) == 0 || b.extent(1) == 0) { /* GCOVR_EXCL_BR_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
        return; /* GCOVR_EXCL_LINE: an empty matrix, which no benchmark passes; kept as KokkosBlas has it */
    }
    KI::TRSM<Space, AI, BI, false, KI::trsm_eti_spec_avail<Space, AI, BI>::value>::trsm(space, side, uplo, trans,
                                                                                      diag, alpha, AI(a), BI(b));
}

} // namespace bmb_kk

#endif
