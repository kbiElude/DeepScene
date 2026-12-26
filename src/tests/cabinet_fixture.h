/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef TESTS_CABINET_FIXTURE_H
#define TESTS_CABINET_FIXTURE_H

#include <string>

namespace Tests
{
    /* A small file like the installers that DependencyPackage is about. */
    class CabinetFixture
    {
    public:
        /* A "program" with a cabinet attached. The cabinet has inner.cab, and that has FL_one_dll ("first file") and FL_two_dll ("second file"). */
        static std::string get_installer_bytes();
    };
}

#endif /* TESTS_CABINET_FIXTURE_H */
