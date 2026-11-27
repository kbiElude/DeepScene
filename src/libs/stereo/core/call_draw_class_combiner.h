/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CORE_CALL_DRAW_CLASS_COMBINER_H
#define STEREO_CORE_CALL_DRAW_CLASS_COMBINER_H

#include "analysis/recipe/types.h"
#include <stdint.h>

namespace Stereo
{
    namespace Core
    {
        /* Says what is made of a call from what the recipe says of the draws it makes. A call can make several draws (a display list), which
         * the driver makes together, so they get one class: affected if any of them is (a list that contains a draw of the scene belongs to
         * the scene), else unaffected if any is, else skipped. The call is pushed only if every one of them is. The live converter and the
         * replay use it, so that both treat such a call alike.
         *
         * It does not allocate: the converter makes one for each block of vertices. Not thread-safe.
         */
        class CallDrawClassCombiner
        {
        public:
            CallDrawClassCombiner();

            void add(const Analysis::Recipe::DrawClass& in_draw_class,
                     const bool&                        in_is_pushed);

            /* Skipped if no draw was added. */
            Analysis::Recipe::DrawClass get_draw_class() const;

            bool has_draws() const;

            /* Whether the draws do not all have the same class. */
            bool has_many_classes() const;

            /* Whether there are draws and every one is pushed. */
            bool is_pushed() const;

        private:
            uint32_t m_class_bits; /* one bit for each class that a draw has */
            bool     m_is_every_draw_pushed;
        };
    }
}

#endif /* STEREO_CORE_CALL_DRAW_CLASS_COMBINER_H */
