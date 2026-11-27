/* API Interceptor (c) 2025 Dominik Witczak
 *
 * This code is licensed under MIT license (see LICENSE.txt for details)
 */
#ifndef STEREO_CONVERTERDLL_GL_EXTENSION_FUNCTIONS_H
#define STEREO_CONVERTERDLL_GL_EXTENSION_FUNCTIONS_H

#include <Windows.h>
#include <GL/gl.h>
#include <stdint.h>

namespace Stereo
{
    namespace ConverterDLL
    {
        /* The OpenGL functions that opengl32.dll does not export (framebuffers, buffers, the active texture unit). They are looked up through the current context. */
        struct GLExtensionFunctions
        {
            typedef void (APIENTRY* ActiveTextureFunc)        (GLenum in_texture);
            typedef void (APIENTRY* BindBufferFunc)           (GLenum in_target, GLuint in_buffer);
            typedef void (APIENTRY* BindFramebufferFunc)      (GLenum in_target, GLuint in_framebuffer);
            typedef void (APIENTRY* BindRenderbufferFunc)     (GLenum in_target, GLuint in_renderbuffer);
            typedef void (APIENTRY* BlitFramebufferFunc)      (GLint in_source_x0, GLint in_source_y0, GLint in_source_x1, GLint in_source_y1,
                                                               GLint in_destination_x0, GLint in_destination_y0, GLint in_destination_x1, GLint in_destination_y1,
                                                               GLbitfield in_mask, GLenum in_filter);
            typedef void (APIENTRY* BufferDataFunc)           (GLenum in_target, ptrdiff_t in_n_bytes, const void* in_data_ptr, GLenum in_usage);
            typedef GLenum (APIENTRY* CheckFramebufferStatusFunc)(GLenum in_target);
            typedef void (APIENTRY* DeleteBuffersFunc)        (GLsizei in_n, const GLuint* in_buffer_ptr);
            typedef void (APIENTRY* DeleteFramebuffersFunc)   (GLsizei in_n, const GLuint* in_framebuffer_ptr);
            typedef void (APIENTRY* DeleteRenderbuffersFunc)  (GLsizei in_n, const GLuint* in_renderbuffer_ptr);
            typedef void (APIENTRY* FramebufferRenderbufferFunc)(GLenum in_target, GLenum in_attachment, GLenum in_renderbuffer_target, GLuint in_renderbuffer);
            typedef void (APIENTRY* GenBuffersFunc)           (GLsizei in_n, GLuint* out_buffer_ptr);
            typedef void (APIENTRY* GenFramebuffersFunc)      (GLsizei in_n, GLuint* out_framebuffer_ptr);
            typedef void (APIENTRY* GenRenderbuffersFunc)     (GLsizei in_n, GLuint* out_renderbuffer_ptr);
            typedef void* (APIENTRY* MapBufferFunc)           (GLenum in_target, GLenum in_access);
            typedef void (APIENTRY* RenderbufferStorageFunc)  (GLenum in_target, GLenum in_internal_format, GLsizei in_width, GLsizei in_height);
            typedef GLboolean (APIENTRY* UnmapBufferFunc)     (GLenum in_target);

            /* Sharing of textures and fences with Direct3D (GL_EXT_memory_object_win32 and GL_EXT_semaphore_win32). */
            typedef void (APIENTRY* CreateMemoryObjectsFunc)      (GLsizei in_n, GLuint* out_memory_ptr);
            typedef void (APIENTRY* DeleteMemoryObjectsFunc)      (GLsizei in_n, const GLuint* in_memory_ptr);
            typedef void (APIENTRY* DeleteSemaphoresFunc)         (GLsizei in_n, const GLuint* in_semaphore_ptr);
            typedef void (APIENTRY* FramebufferTexture2DFunc)     (GLenum in_target, GLenum in_attachment, GLenum in_texture_target, GLuint in_texture, GLint in_level);
            typedef void (APIENTRY* GenSemaphoresFunc)            (GLsizei in_n, GLuint* out_semaphore_ptr);
            typedef void (APIENTRY* GetUnsignedBytevFunc)         (GLenum in_name, GLubyte* out_data_ptr);
            typedef void (APIENTRY* ImportMemoryWin32NameFunc)    (GLuint in_memory, uint64_t in_n_bytes, GLenum in_handle_type, const void* in_name_ptr);
            typedef void (APIENTRY* ImportSemaphoreWin32NameFunc) (GLuint in_semaphore, GLenum in_handle_type, const void* in_name_ptr);
            typedef void (APIENTRY* MemoryObjectParameterivFunc)  (GLuint in_memory, GLenum in_name, const GLint* in_value_ptr);
            typedef void (APIENTRY* SemaphoreParameterui64vFunc)  (GLuint in_semaphore, GLenum in_name, const uint64_t* in_value_ptr);
            typedef void (APIENTRY* SignalSemaphoreFunc)          (GLuint in_semaphore, GLuint in_n_buffers, const GLuint* in_buffer_ptr, GLuint in_n_textures,
                                                                   const GLuint* in_texture_ptr, const GLenum* in_layout_ptr);
            typedef void (APIENTRY* TexStorageMem2DFunc)          (GLenum in_target, GLsizei in_n_levels, GLenum in_internal_format, GLsizei in_width, GLsizei in_height,
                                                                   GLuint in_memory, uint64_t in_offset);

            ActiveTextureFunc           active_texture_func_ptr            = nullptr; /* optional: needed only by a program that uses more than one texture unit */
            BindBufferFunc              bind_buffer_func_ptr               = nullptr; /* optional: without buffers, the images of the eyes are read immediately */
            BindFramebufferFunc         bind_framebuffer_func_ptr          = nullptr;
            BindRenderbufferFunc        bind_renderbuffer_func_ptr         = nullptr;
            BlitFramebufferFunc         blit_framebuffer_func_ptr          = nullptr; /* optional: shows the left eye in the application's window when no other program shows the images */
            BufferDataFunc              buffer_data_func_ptr               = nullptr;
            CheckFramebufferStatusFunc  check_framebuffer_status_func_ptr  = nullptr;
            DeleteBuffersFunc           delete_buffers_func_ptr            = nullptr;
            DeleteFramebuffersFunc      delete_framebuffers_func_ptr       = nullptr;
            DeleteRenderbuffersFunc     delete_renderbuffers_func_ptr      = nullptr;
            FramebufferRenderbufferFunc framebuffer_renderbuffer_func_ptr  = nullptr;
            GenBuffersFunc              gen_buffers_func_ptr               = nullptr;
            GenFramebuffersFunc         gen_framebuffers_func_ptr          = nullptr;
            GenRenderbuffersFunc        gen_renderbuffers_func_ptr         = nullptr;
            MapBufferFunc               map_buffer_func_ptr                = nullptr;
            RenderbufferStorageFunc     renderbuffer_storage_func_ptr      = nullptr;
            UnmapBufferFunc             unmap_buffer_func_ptr              = nullptr;

            /* The functions of sharing; set by load_sharing() only. */
            CreateMemoryObjectsFunc      create_memory_objects_func_ptr       = nullptr;
            DeleteMemoryObjectsFunc      delete_memory_objects_func_ptr       = nullptr;
            DeleteSemaphoresFunc         delete_semaphores_func_ptr           = nullptr;
            FramebufferTexture2DFunc     framebuffer_texture_2d_func_ptr      = nullptr;
            GenSemaphoresFunc            gen_semaphores_func_ptr              = nullptr;
            GetUnsignedBytevFunc         get_unsigned_bytev_func_ptr          = nullptr;
            ImportMemoryWin32NameFunc    import_memory_win32_name_func_ptr    = nullptr;
            ImportSemaphoreWin32NameFunc import_semaphore_win32_name_func_ptr = nullptr;
            MemoryObjectParameterivFunc  memory_object_parameteriv_func_ptr   = nullptr;
            SemaphoreParameterui64vFunc  semaphore_parameterui64v_func_ptr    = nullptr;
            SignalSemaphoreFunc          signal_semaphore_func_ptr            = nullptr;
            TexStorageMem2DFunc          tex_storage_mem_2d_func_ptr          = nullptr;

            /* Finds the functions, using the extension (EXT) versions when the context lacks the core ones. Returns false if a required function is missing. */
            bool load();

            /* Finds the functions that sharing textures with Direct3D needs, the blit among them. Returns false if one is missing. Call it
             * after load().
             */
            bool load_sharing();

        private:
            /* wglGetProcAddress reports a missing function with a few small values (1, 2, 3 and -1) as well as with zero. */
            template<typename FuncType>
            static bool find_function(const char* in_name_ptr,
                                      FuncType*   out_func_ptr_ptr);
        };
    }
}

#endif /* STEREO_CONVERTERDLL_GL_EXTENSION_FUNCTIONS_H */
