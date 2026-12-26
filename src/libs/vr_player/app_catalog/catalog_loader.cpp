/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#include "analysis/recipe/recipe_loader.h"
#include "utils/files/directory_operations.h"
#include "utils/files/sha256.h"
#include "utils/strings/ascii_text.h"
#include "vr_player/app_catalog/catalog_loader.h"
#include <algorithm>
#include <set>

void VRPlayer::AppCatalog::CatalogLoader::add_dependencies(const std::vector<std::string>&                               in_dependency_vec,
                                                           const std::vector<VRPlayer::AppInstaller::DependencyPackage>& in_package_vec,
                                                           AppEntry*                                                     inout_app_ptr)
{
    /* A dependency is only a name in the recipe. Which package has it is the same for every application, so the catalog says it once. */
    for (const auto& dependency : in_dependency_vec)
    {
        bool is_found = false;

        for (const auto& package : in_package_vec)
        {
            VRPlayer::AppInstaller::DependencyPackage needed_package = package;

            needed_package.file_vec.clear();

            for (const auto& file : package.file_vec)
            {
                if (is_found       == false      &&
                    file.file_name == dependency)
                {
                    is_found = true;

                    needed_package.file_vec.push_back(file);
                }
            }

            if (needed_package.file_vec.empty() == false)
            {
                const auto is_same_package_func = [&needed_package](const VRPlayer::AppInstaller::DependencyPackage& in_package)
                {
                    return (in_package.sha256_hex == needed_package.sha256_hex);
                };
                auto&      app_package_vec      = inout_app_ptr->dependency_package_vec;
                const auto app_package_iterator = std::find_if(app_package_vec.begin(),
                                                               app_package_vec.end  (),
                                                               is_same_package_func);

                if (app_package_iterator == app_package_vec.end() )
                {
                    app_package_vec.push_back(needed_package);
                }
                else
                {
                    app_package_iterator->file_vec.push_back(needed_package.file_vec.at(0) );
                }
            }
        }

        if (is_found == false)
        {
            inout_app_ptr->unavailable_reason = "The recipe needs "                                 +
                                                dependency                                          +
                                                ", and the catalog does not say where to get it.";
        }
    }
}

void VRPlayer::AppCatalog::CatalogLoader::check_availability(const std::string&                                            in_title,
                                                             const std::vector<VRPlayer::AppInstaller::DependencyPackage>& in_package_vec,
                                                             AppEntry*                                                     inout_app_ptr)
{
    std::string              error;
    Analysis::Recipe::Recipe recipe;

    inout_app_ptr->name = in_title;

    if (Utils::Files::DirectoryOperations::is_file(inout_app_ptr->recipe_path) == false)
    {
        inout_app_ptr->unavailable_reason = "The recipe cannot be found: " +
                                            inout_app_ptr->recipe_path;
    }
    else
    if (Analysis::Recipe::RecipeLoader::load(inout_app_ptr->recipe_path,
                                             &recipe,
                                             &error) == false)
    {
        inout_app_ptr->unavailable_reason = "The recipe is not valid: " +
                                            error;
    }
    else
    {
        inout_app_ptr->description                   = recipe.target_description;
        inout_app_ptr->install_spec.executable_patch = recipe.executable_patch;
        inout_app_ptr->install_spec.executable_path  = inout_app_ptr->executable_path;
        inout_app_ptr->overlay_parallax              = recipe.comfort.overlay_parallax;

        if (inout_app_ptr->name.empty() )
        {
            inout_app_ptr->name = recipe.target_name;
        }
    }

    add_dependencies(recipe.dependency_vec,
                     in_package_vec,
                     inout_app_ptr);

    if (inout_app_ptr->unavailable_reason.empty() )
    {
        const bool is_executable_found = Utils::Files::DirectoryOperations::is_file(inout_app_ptr->executable_path);

        if (is_executable_found == false)
        {
            if (inout_app_ptr->install_spec.url_vec.empty() )
            {
                inout_app_ptr->unavailable_reason = "The application cannot be found: " +
                                                    inout_app_ptr->executable_path;
            }
            else
            {
                inout_app_ptr->is_download_needed = true;
            }
        }
    }

    if (inout_app_ptr->name.empty() )
    {
        inout_app_ptr->name = inout_app_ptr->id;
    }
}

bool VRPlayer::AppCatalog::CatalogLoader::is_absolute_path(const std::string& in_path)
{
    /* Absolute means a drive path (C:...) or a network share (\\server...). A path that starts with a single separator is relative to the current drive. */
    const size_t n_characters = in_path.size();
    bool         result       = false;

    if (n_characters >= 2)
    {
        const char first_character  = in_path.at(0);
        const char second_character = in_path.at(1);

        result = (second_character == ':'  ||
                  (first_character  == '\\' &&
                   second_character == '\\') );
    }

    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::load(const std::string& in_filename,
                                               Catalog*           out_catalog_ptr,
                                               std::string*       out_error_ptr)
{
    bool        result = false;
    std::string text;

    if (Utils::Json::JsonReader::read_file(in_filename,
                                           &text) == false)
    {
        *out_error_ptr = "Cannot open " + in_filename;

        goto end;
    }

    {
        const std::string resolved_filename = resolve_path(std::string(),
                                                           in_filename);
        const std::string directory         = Utils::Files::DirectoryOperations::get_parent_directory(resolved_filename);

        result = parse(text,
                       directory,
                       out_catalog_ptr,
                       out_error_ptr);
    }

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse(const std::string& in_text,
                                                const std::string& in_base_directory,
                                                Catalog*           out_catalog_ptr,
                                                std::string*       out_error_ptr)
{
    constexpr double SUPPORTED_CATALOG_VERSION = 0.0;

    std::string                                            json_error;
    std::set<std::string>                                  id_set;
    std::vector<VRPlayer::AppInstaller::DependencyPackage> package_vec;
    const Utils::Json::JsonValue*                          packages_ptr = nullptr;
    Utils::Json::JsonValue                                 root;
    bool                                                   result       = false;

    *out_catalog_ptr = Catalog();

    const std::string catalog_text = Utils::Json::JsonReader::strip_byte_order_mark(in_text);

    if (Utils::Json::JsonReader::parse(catalog_text,
                                       &root,
                                       &json_error) == false)
    {
        *out_error_ptr = "Not valid JSON: " +
                         json_error;

        goto end;
    }

    if (root.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = "The catalog must be a JSON object";

        goto end;
    }

    {
        const std::string* unknown_key_ptr = root.find_unknown_key_ptr({"apps", "catalog_version", "dependency_packages"});

        if (unknown_key_ptr != nullptr)
        {
            *out_error_ptr = "unknown field \"" +
                             *unknown_key_ptr   +
                             "\"";

            goto end;
        }
    }

    {
        const auto& version_value = root.at("catalog_version");

        if (version_value.type         != Utils::Json::JsonValueType::NUMBER ||
            version_value.number_value != SUPPORTED_CATALOG_VERSION)
        {
            *out_error_ptr = "catalog_version: must be 0";

            goto end;
        }
    }

    packages_ptr = root.find_ptr("dependency_packages");

    if (packages_ptr != nullptr)
    {
        if (packages_ptr->type != Utils::Json::JsonValueType::ARRAY)
        {
            *out_error_ptr = "dependency_packages: expected a list";

            goto end;
        }

        for (size_t n_package = 0;
                    n_package < packages_ptr->item_vec.size();
                  ++n_package)
        {
            VRPlayer::AppInstaller::DependencyPackage package;
            const std::string                         path    = "dependency_packages["    +
                                                                std::to_string(n_package) +
                                                                "]";

            if (parse_dependency_package(packages_ptr->item_vec.at(n_package),
                                         path,
                                        &package,
                                         out_error_ptr) == false)
            {
                goto end;
            }

            package_vec.push_back(package);
        }
    }

    if (root.at("apps").type != Utils::Json::JsonValueType::ARRAY)
    {
        *out_error_ptr = "apps: expected a list";

        goto end;
    }

    for (size_t n_app = 0;
                n_app < root.at("apps").item_vec.size();
              ++n_app)
    {
        AppEntry          app;
        const std::string path  = "apps[" + std::to_string(n_app) + "]";
        std::string       title;

        if (parse_app(root.at("apps").item_vec.at(n_app),
                      path,
                      in_base_directory,
                     &app,
                     &title,
                      out_error_ptr) == false)
        {
            goto end;
        }

        if (id_set.insert(app.id).second == false)
        {
            *out_error_ptr = path                                +
                             ".id: \""                           +
                             app.id                              +
                             "\" is used by another application";

            goto end;
        }

        check_availability(title,
                           package_vec,
                          &app);

        out_catalog_ptr->app_vec.push_back(app);
    }

    /* Sorted by name, ignoring case, then by id. */
    {
        const auto is_listed_before_func = [](const AppEntry& in_a,
                                              const AppEntry& in_b)
        {
            const std::string name_a = Utils::Strings::AsciiText::to_lower(in_a.name);
            const std::string name_b = Utils::Strings::AsciiText::to_lower(in_b.name);

            return (name_a != name_b) ? (name_a < name_b)
                                      : (in_a.id < in_b.id);
        };

        std::stable_sort(out_catalog_ptr->app_vec.begin(),
                         out_catalog_ptr->app_vec.end  (),
                         is_listed_before_func);
    }

    result = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_app(const Utils::Json::JsonValue& in_app,
                                                    const std::string&            in_path,
                                                    const std::string&            in_base_directory,
                                                    AppEntry*                     out_app_ptr,
                                                    std::string*                  out_title_ptr,
                                                    std::string*                  out_error_ptr)
{
    std::string executable;
    std::string recipe;
    bool        result            = false;
    std::string working_directory;

    if (in_app.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path                +
                         ": expected an object";

        goto end;
    }

    {
        const std::string* unknown_key_ptr = in_app.find_unknown_key_ptr({"arguments",
                                                                          "download",
                                                                          "executable",
                                                                          "eye_aspect",
                                                                          "has_intense_motion",
                                                                          "id",
                                                                          "launch_button",
                                                                          "recipe",
                                                                          "terminate_when_stalled",
                                                                          "thumbnail",
                                                                          "title",
                                                                          "unavailable_reason",
                                                                          "untick_checkboxes",
                                                                          "working_directory"});

        if (unknown_key_ptr != nullptr)
        {
            *out_error_ptr = in_path + ": unknown field \"" + *unknown_key_ptr + "\"";

            goto end;
        }
    }

    {
        bool is_parsed = parse_string(in_app,
                                      "id",
                                      true, /* in_is_required */
                                      in_path,
                                     &out_app_ptr->id,
                                      out_error_ptr);

        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "recipe",
                                     true, /* in_is_required */
                                     in_path,
                                    &recipe,
                                     out_error_ptr);
        }

        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "executable",
                                     true, /* in_is_required */
                                     in_path,
                                    &executable,
                                     out_error_ptr);
        }

        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "arguments",
                                     false, /* in_is_required */
                                     in_path,
                                    &out_app_ptr->arguments,
                                     out_error_ptr);
        }

        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "launch_button",
                                     false, /* in_is_required */
                                     in_path,
                                    &out_app_ptr->launch_button_text,
                                     out_error_ptr);
        }

        if (is_parsed)
        {
            is_parsed = parse_string_list(in_app,
                                          "untick_checkboxes",
                                          in_path,
                                         &out_app_ptr->untick_checkbox_text_vec,
                                          out_error_ptr);
        }

        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "working_directory",
                                     false, /* in_is_required */
                                     in_path,
                                    &working_directory,
                                     out_error_ptr);
        }

        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "title",
                                     false, /* in_is_required */
                                     in_path,
                                     out_title_ptr,
                                     out_error_ptr);
        }

        /* Optional. Marks an application whose recipe exists but that the player cannot start, for example an application of a kind that the built-in
         * converter does not convert (its recipe is for the replay tools). The value is the reason shown to the user.
         */
        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "unavailable_reason",
                                     false, /* in_is_required */
                                     in_path,
                                    &out_app_ptr->unavailable_reason,
                                     out_error_ptr);
        }

        /* Optional. The address of a picture of the application, shown in its card. It is downloaded once and kept in the thumbnails folder next to the catalog. */
        if (is_parsed)
        {
            is_parsed = parse_string(in_app,
                                     "thumbnail",
                                     false, /* in_is_required */
                                     in_path,
                                    &out_app_ptr->thumbnail_url,
                                     out_error_ptr);
        }

        if (is_parsed == false)
        {
            goto end;
        }
    }

    if (out_app_ptr->thumbnail_url.empty() == false)
    {
        const int scheme_difference = out_app_ptr->thumbnail_url.compare(0,
                                                                         8,
                                                                         "https://");

        if (scheme_difference != 0)
        {
            *out_error_ptr = in_path + ".thumbnail: expected an address of https";

            goto end;
        }
    }

    if (out_app_ptr->id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string::npos)
    {
        *out_error_ptr = in_path + ".id: only letters, digits, '-' and '_' are allowed";

        goto end;
    }

    out_app_ptr->executable_path   = resolve_path(in_base_directory,
                                                  executable);

    /* Optional. Marks an application whose camera moves so abruptly that it can cause nausea in a headset. */
    {
        const auto* intense_motion_ptr = in_app.find_ptr("has_intense_motion");

        if (intense_motion_ptr != nullptr)
        {
            if (intense_motion_ptr->type != Utils::Json::JsonValueType::BOOL)
            {
                *out_error_ptr = in_path                                        +
                                 ".has_intense_motion: expected true or false";

                goto end;
            }

            out_app_ptr->has_intense_motion = intense_motion_ptr->bool_value;
        }
    }

    {
        const auto* termination_ptr = in_app.find_ptr("terminate_when_stalled");

        if (termination_ptr != nullptr)
        {
            if (parse_stall_termination(*termination_ptr,
                                        in_path + ".terminate_when_stalled",
                                       &out_app_ptr->stall_termination,
                                        out_error_ptr) == false)
            {
                goto end;
            }
        }
    }

    {
        const auto* aspect_ptr = in_app.find_ptr("eye_aspect");

        if (aspect_ptr != nullptr)
        {
            if (parse_eye_aspect(*aspect_ptr,
                                 in_path + ".eye_aspect",
                                &out_app_ptr->eye_aspect,
                                 out_error_ptr) == false)
            {
                goto end;
            }
        }
    }

    {
        const auto* download_ptr = in_app.find_ptr("download");

        if (download_ptr != nullptr)
        {
            const std::string install_directory = resolve_path(in_base_directory,
                                                               out_app_ptr->id);

            if (parse_download(*download_ptr,
                               in_path + ".download",
                               install_directory,
                              &out_app_ptr->install_spec,
                               out_error_ptr) == false)
            {
                goto end;
            }

            /* The executable must be inside the downloaded directory. A catalog that says otherwise is wrong. */
            const size_t n_directory_characters  = install_directory.size() + 1;
            const size_t n_executable_characters = out_app_ptr->executable_path.size();
            bool         is_outside_directory    = true;

            if (n_executable_characters > n_directory_characters)
            {
                const std::string directory_with_separator = install_directory + "\\";
                const char* const directory_ptr            = directory_with_separator.c_str();
                const char* const executable_path_ptr      = out_app_ptr->executable_path.c_str();
                const int         path_difference          = _strnicmp(executable_path_ptr,
                                                                       directory_ptr,
                                                                       n_directory_characters);

                is_outside_directory = (path_difference != 0);
            }

            if (is_outside_directory)
            {
                *out_error_ptr = in_path                                   +
                                 ".executable: has to be in "              +
                                 install_directory                         +
                                 " for an application which is downloaded";

                goto end;
            }
        }
    }
    if (out_app_ptr->thumbnail_url.empty() == false)
    {
        /* The file keeps the kind of the picture that the address names (a .gif stays a .gif). The decoder goes by the contents, not by the name. */
        const size_t n_dot      = out_app_ptr->thumbnail_url.find_last_of('.');
        const size_t n_slash    = out_app_ptr->thumbnail_url.find_last_of('/');
        std::string  extension  = (n_dot != std::string::npos && n_dot > n_slash) ? out_app_ptr->thumbnail_url.substr(n_dot)
                                                                                  : std::string();

        if (extension.size() < 2 ||
            extension.size() > 5 ||
            extension.find_first_not_of(".abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != std::string::npos)
        {
            extension = ".img";
        }

        out_app_ptr->thumbnail_path = resolve_path(in_base_directory,
                                                   "thumbnails\\" + out_app_ptr->id + extension);
    }

    out_app_ptr->recipe_path       = resolve_path(in_base_directory,
                                                  recipe);
    out_app_ptr->working_directory = (working_directory.empty() ) ? Utils::Files::DirectoryOperations::get_parent_directory(out_app_ptr->executable_path)
                                                                  : resolve_path (in_base_directory,
                                                                                  working_directory);

    result = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_dependency_package(const Utils::Json::JsonValue&              in_package,
                                                                   const std::string&                         in_path,
                                                                   VRPlayer::AppInstaller::DependencyPackage* out_package_ptr,
                                                                   std::string*                               out_error_ptr)
{
    const auto*              files_ptr         = in_package.find_ptr("files");
    const bool               has_files         = (files_ptr                 != nullptr                          &&
                                                  files_ptr->type           == Utils::Json::JsonValueType::ARRAY);
    int                      page_difference   = 0;
    bool                     result            = false;
    const std::string* const unknown_key_ptr   = in_package.find_unknown_key_ptr({"cabinet",
                                                                                  "files",
                                                                                  "instructions",
                                                                                  "notice",
                                                                                  "page",
                                                                                  "sha256",
                                                                                  "size",
                                                                                  "urls"});

    if (unknown_key_ptr != nullptr)
    {
        *out_error_ptr = in_path              +
                         ": unknown field \"" +
                         *unknown_key_ptr     +
                         "\"";

        goto end;
    }

    if (parse_download_source(in_package,
                              in_path,
                              out_package_ptr,
                              out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_string(in_package,
                     "cabinet",
                     false, /* in_is_required */
                     in_path,
                    &out_package_ptr->cabinet_name,
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_text_lines(in_package,
                         "instructions",
                         in_path,
                        &out_package_ptr->instructions,
                         out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_text_lines(in_package,
                         "notice",
                         in_path,
                        &out_package_ptr->notice,
                         out_error_ptr) == false)
    {
        goto end;
    }

    if (has_files)
    {
        for (const auto& file_value : files_ptr->item_vec)
        {
            VRPlayer::AppInstaller::DependencyFile file;
            size_t                                 n_directory_character = 0;

            if (parse_string(file_value,
                             "name",
                             true, /* in_is_required */
                             in_path + ".files",
                            &file.file_name,
                             out_error_ptr) == false)
            {
                goto end;
            }

            if (parse_string(file_value,
                             "in_package",
                             true, /* in_is_required */
                             in_path + ".files",
                            &file.name_in_package,
                             out_error_ptr) == false)
            {
                goto end;
            }

            if (parse_hash(file_value,
                           in_path + ".files",
                          &file.sha256_hex,
                           out_error_ptr) == false)
            {
                goto end;
            }

            /* The file is written under this name, next to an application. */
            n_directory_character = file.file_name.find_first_of("\\/:");

            if (n_directory_character != std::string::npos)
            {
                *out_error_ptr = in_path                                              +
                                 ".files: expected names without a directory, not \"" +
                                 file.file_name                                       +
                                 "\"";

                goto end;
            }

            out_package_ptr->file_vec.push_back(file);
        }
    }

    if (out_package_ptr->file_vec.empty    () ||
        out_package_ptr->instructions.empty() ||
        out_package_ptr->notice.empty      () )
    {
        *out_error_ptr = in_path                                                       +
                         ": \"files\", \"instructions\" and \"notice\" are all needed";

        goto end;
    }

    /* The window opens the page in the browser. */
    if (out_package_ptr->page_url.empty() == false)
    {
        page_difference = out_package_ptr->page_url.compare(0,
                                                            8,
                                                            "https://");
    }

    if (page_difference != 0)
    {
        *out_error_ptr = in_path                                +
                         ".page: expected an address of https";

        goto end;
    }

    result = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_download(const Utils::Json::JsonValue&        in_download,
                                                         const std::string&                   in_path,
                                                         const std::string&                   in_install_directory,
                                                         VRPlayer::AppInstaller::InstallSpec* out_spec_ptr,
                                                         std::string*                         out_error_ptr)
{
    bool result = false;

    if (in_download.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path                +
                         ": expected an object";

        goto end;
    }

    {
        const std::string* unknown_key_ptr = in_download.find_unknown_key_ptr({"page",
                                                                               "sha256",
                                                                               "size",
                                                                               "unpacked_size",
                                                                               "urls"});

        if (unknown_key_ptr != nullptr)
        {
            *out_error_ptr = in_path + ": unknown field \"" + *unknown_key_ptr + "\"";

            goto end;
        }
    }

    out_spec_ptr->install_directory = in_install_directory;

    if (parse_download_source(in_download,
                              in_path,
                              out_spec_ptr,
                              out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_number(in_download,
                     "unpacked_size",
                     in_path,
                    &out_spec_ptr->n_unpacked_bytes_max,
                     out_error_ptr) == false)
    {
        goto end;
    }

    result = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_download_source(const Utils::Json::JsonValue&           in_download,
                                                                const std::string&                      in_path,
                                                                VRPlayer::AppInstaller::DownloadSource* out_source_ptr,
                                                                std::string*                            out_error_ptr)
{
    bool result = false;

    {
        bool        are_urls_valid = false;
        const auto* urls_ptr       = in_download.find_ptr("urls");

        if (urls_ptr != nullptr)
        {
            const bool is_empty = urls_ptr->item_vec.empty();
            const bool is_list  = (urls_ptr->type == Utils::Json::JsonValueType::ARRAY);

            are_urls_valid = (is_list &&
                              is_empty == false);
        }

        if (are_urls_valid == false)
        {
            *out_error_ptr = in_path + ".urls: expected a list of addresses, with one at least";

            goto end;
        }

        for (size_t n_url = 0;
                    n_url < urls_ptr->item_vec.size();
                  ++n_url)
        {
            const Utils::Json::JsonValue& url_value = urls_ptr->item_vec.at(n_url);

            bool is_https_address = false;

            if (url_value.type == Utils::Json::JsonValueType::STRING)
            {
                const int scheme_difference = url_value.string_value.compare(0,
                                                                             8,
                                                                             "https://");

                is_https_address = (scheme_difference == 0);
            }

            if (is_https_address == false)
            {
                *out_error_ptr = in_path                           +
                                 ".urls["                          +
                                 std::to_string(n_url)             +
                                 "]: expected an address of https";

                goto end;
            }

            out_source_ptr->url_vec.push_back(url_value.string_value);
        }
    }

    if (parse_hash(in_download,
                   in_path,
                  &out_source_ptr->sha256_hex,
                   out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_number(in_download,
                     "size",
                     in_path,
                    &out_source_ptr->n_archive_bytes,
                     out_error_ptr) == false)
    {
        goto end;
    }

    if (parse_string(in_download,
                     "page",
                     false, /* in_is_required */
                     in_path,
                    &out_source_ptr->page_url,
                     out_error_ptr) == false)
    {
        goto end;
    }

    result = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_eye_aspect(const Utils::Json::JsonValue& in_aspect,
                                                           const std::string&            in_path,
                                                           EyeAspect*                    out_aspect_ptr,
                                                           std::string*                  out_error_ptr)
{
    constexpr double N_RATIO_MAX = 100.0;

    bool result = false;

    if (in_aspect.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path                +
                         ": expected an object";

        goto end;
    }

    {
        const std::string* unknown_key_ptr = in_aspect.find_unknown_key_ptr({"height",
                                                                             "width"});

        if (unknown_key_ptr != nullptr)
        {
            *out_error_ptr = in_path              +
                             ": unknown field \"" +
                             *unknown_key_ptr     +
                             "\"";

            goto end;
        }
    }

    result = true;

    for (const auto& field : {std::make_pair("height",
                                             &out_aspect_ptr->height),
                              std::make_pair("width",
                                             &out_aspect_ptr->width)})
    {
        if (result)
        {
            const auto* value_ptr = in_aspect.find_ptr(field.first);

            if (value_ptr               == nullptr                                                            ||
                value_ptr->type         != Utils::Json::JsonValueType::NUMBER                                 ||
                value_ptr->number_value <  1.0                                                                ||
                value_ptr->number_value >  N_RATIO_MAX                                                        ||
                value_ptr->number_value != static_cast<double>(static_cast<uint32_t>(value_ptr->number_value) ) )
            {
                *out_error_ptr = in_path                                 +
                                 "."                                     +
                                 field.first                             +
                                 ": expected a whole number, from 1 to 100";

                result = false;
            }
            else
            {
                *field.second = static_cast<uint32_t>(value_ptr->number_value);
            }
        }
    }

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_hash(const Utils::Json::JsonValue& in_object,
                                                     const std::string&            in_path,
                                                     std::string*                  out_hash_hex_ptr,
                                                     std::string*                  out_error_ptr)
{
    bool result = parse_string(in_object,
                               "sha256",
                               true, /* in_is_required */
                               in_path,
                               out_hash_hex_ptr,
                               out_error_ptr);

    if (result)
    {
        *out_hash_hex_ptr = Utils::Strings::AsciiText::to_lower(*out_hash_hex_ptr);
        result            = Utils::Files::Sha256::is_hash_hex  (*out_hash_hex_ptr);

        if (result == false)
        {
            *out_error_ptr = in_path                              +
                             ".sha256: expected 64 digits of hex";
        }
    }

    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_number(const Utils::Json::JsonValue& in_object,
                                                       const std::string&            in_key,
                                                       const std::string&            in_path,
                                                       uint64_t*                     out_number_ptr,
                                                       std::string*                  out_error_ptr)
{
    constexpr double N_BYTES_MAX = 4294967296.0;

    const auto* value_ptr = in_object.find_ptr(in_key);
    bool        result    = false;

    if (value_ptr               == nullptr                                                            ||
        value_ptr->type         != Utils::Json::JsonValueType::NUMBER                                 ||
        value_ptr->number_value <  1.0                                                                ||
        value_ptr->number_value >  N_BYTES_MAX                                                        ||
        value_ptr->number_value != static_cast<double>(static_cast<uint64_t>(value_ptr->number_value) ) )
    {
        *out_error_ptr = in_path                                                    +
                         "."                                                        +
                         in_key                                                     +
                         ": expected a whole number of bytes, from 1 to 4294967296";

        goto end;
    }

    *out_number_ptr = static_cast<uint64_t>(value_ptr->number_value);
    result          = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_stall_termination(const Utils::Json::JsonValue& in_termination,
                                                                  const std::string&            in_path,
                                                                  StallTermination*             out_termination_ptr,
                                                                  std::string*                  out_error_ptr)
{
    constexpr double N_SECONDS_MAX = 86400.0;

    bool result = false;

    if (in_termination.type != Utils::Json::JsonValueType::OBJECT)
    {
        *out_error_ptr = in_path                +
                         ": expected an object";

        goto end;
    }

    {
        const std::string* unknown_key_ptr = in_termination.find_unknown_key_ptr({"after_seconds",
                                                                                  "no_frames_seconds"});

        if (unknown_key_ptr != nullptr)
        {
            *out_error_ptr = in_path              +
                             ": unknown field \"" +
                             *unknown_key_ptr     +
                             "\"";

            goto end;
        }
    }

    result = true;

    for (const auto& field : {std::make_pair("after_seconds",
                                             &out_termination_ptr->after_n_seconds),
                              std::make_pair("no_frames_seconds",
                                             &out_termination_ptr->no_frames_n_seconds)})
    {
        if (result)
        {
            const auto* value_ptr = in_termination.find_ptr(field.first);

            if (value_ptr               == nullptr                                                            ||
                value_ptr->type         != Utils::Json::JsonValueType::NUMBER                                 ||
                value_ptr->number_value <  1.0                                                                ||
                value_ptr->number_value >  N_SECONDS_MAX                                                      ||
                value_ptr->number_value != static_cast<double>(static_cast<uint32_t>(value_ptr->number_value) ) )
            {
                *out_error_ptr = in_path                                                +
                                 "."                                                    +
                                 field.first                                            +
                                 ": expected a whole number of seconds, from 1 to 86400";

                result = false;
            }
            else
            {
                *field.second = static_cast<uint32_t>(value_ptr->number_value);
            }
        }
    }

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_string(const Utils::Json::JsonValue& in_object,
                                                       const std::string&            in_key,
                                                       const bool&                   in_is_required,
                                                       const std::string&            in_path,
                                                       std::string*                  out_string_ptr,
                                                       std::string*                  out_error_ptr)
{
    const auto* value_ptr = in_object.find_ptr(in_key);
    bool        result    = false;

    if (value_ptr == nullptr)
    {
        if (in_is_required)
        {
            *out_error_ptr = in_path        +
                             "."            +
                             in_key         +
                             ": is missing";

            goto end;
        }

        result = true;

        goto end;
    }

    {
        const bool is_text_empty = value_ptr->string_value.empty();

        if (value_ptr->type != Utils::Json::JsonValueType::STRING ||
            (in_is_required                                       &&
             is_text_empty) )
        {
            *out_error_ptr = in_path                                         +
                             "."                                             +
                             in_key                                          +
                             ": expected "                                   +
                             ((in_is_required) ? "a text which is not empty"
                                               : "a text");

            goto end;
        }
    }

    *out_string_ptr = value_ptr->string_value;
    result          = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_string_list(const Utils::Json::JsonValue& in_object,
                                                            const std::string&            in_key,
                                                            const std::string&            in_path,
                                                            std::vector<std::string>*     out_string_vec_ptr,
                                                            std::string*                  out_error_ptr)
{
    const auto* value_ptr = in_object.find_ptr(in_key);
    bool        is_valid  = true;
    bool        result    = false;

    out_string_vec_ptr->clear();

    if (value_ptr != nullptr)
    {
        const bool is_empty = value_ptr->item_vec.empty();

        is_valid = (value_ptr->type == Utils::Json::JsonValueType::ARRAY &&
                    is_empty        == false);

        if (is_valid)
        {
            for (const auto& item : value_ptr->item_vec)
            {
                const bool is_text_empty = item.string_value.empty();

                is_valid = (is_valid                                           &&
                            item.type     == Utils::Json::JsonValueType::STRING &&
                            is_text_empty == false);

                out_string_vec_ptr->push_back(item.string_value);
            }
        }
    }

    if (is_valid == false)
    {
        *out_error_ptr = in_path                                             +
                         "."                                                 +
                         in_key                                              +
                         ": expected a list of texts which are not empty, with one at least";

        goto end;
    }

    result = true;

end:
    return result;
}

bool VRPlayer::AppCatalog::CatalogLoader::parse_text_lines(const Utils::Json::JsonValue& in_object,
                                                           const std::string&            in_key,
                                                           const std::string&            in_path,
                                                           std::string*                  out_text_ptr,
                                                           std::string*                  out_error_ptr)
{
    std::vector<std::string> line_vec;
    const bool               result   = parse_string_list(in_object,
                                                          in_key,
                                                          in_path,
                                                         &line_vec,
                                                          out_error_ptr);

    out_text_ptr->clear();

    for (const auto& line : line_vec)
    {
        if (out_text_ptr->empty() == false)
        {
            *out_text_ptr += "\n";
        }

        *out_text_ptr += line;
    }

    return result;
}

std::string VRPlayer::AppCatalog::CatalogLoader::resolve_path(const std::string& in_base_directory,
                                                              const std::string& in_path)
{
    const bool               has_base_directory = (in_base_directory.empty() == false);
    const bool               is_absolute        = is_absolute_path(in_path);
    std::string              joined             = (is_absolute || has_base_directory == false) ? in_path
                                                                                               : in_base_directory +
                                                                                                 "\\"              +
                                                                                                 in_path;
    std::vector<std::string> part_vec;
    std::string              result;
    size_t                   start              = 0;

    std::replace(joined.begin(),
                 joined.end  (),
                 '/',
                 '\\');

    /* "." and ".." parts are resolved, so that the displayed path is the real location of the file. A ".." with nothing to remove is kept. */
    while (start <= joined.size() )
    {
        size_t            end  = joined.find('\\',
                                             start);
        const size_t      stop = (end == std::string::npos) ? joined.size()
                                                            : end;
        const std::string part = joined.substr(start,
                                               stop - start);

        bool can_remove_previous = false;

        /* A ".." removes the part before it, unless that part is itself a ".." or a drive. */
        if (part == "..")
        {
            const bool has_previous = (part_vec.empty() == false);

            if (has_previous)
            {
                const std::string& previous_part  = part_vec.back();
                const size_t       drive_position = previous_part.find(':');

                can_remove_previous = (previous_part  != ".." &&
                                       drive_position == std::string::npos);
            }
        }

        if (part == ".")
        {
            /* Nothing to add. */
        }
        else
        if (can_remove_previous)
        {
            part_vec.pop_back();
        }
        else
        {
            part_vec.push_back(part);
        }

        start = stop + 1;
    }

    for (size_t n_part = 0;
                n_part < part_vec.size();
              ++n_part)
    {
        result += (n_part > 0) ? "\\" + part_vec.at(n_part)
                               :        part_vec.at(n_part);
    }

    return result;
}
