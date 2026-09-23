/*
 * Copyright (C) 2014  LINK/2012 <dma_2012@hotmail.com>
 * Licensed under the MIT License, see LICENSE at top level directory.
 * 
 * Arguments Translation System 
 *      Base and basic classes
 * 
 */

#ifndef ARGS_TRANSLATOR_XTRANSLATOR_PATH_HPP
#define	ARGS_TRANSLATOR_XTRANSLATOR_PATH_HPP

//
#include "translator_basic.hpp"


/*
 *  Helper function
 *  Builds a path and checks if it exists, if yes sets @arg and returns true 
 */
template<class T, class M, class F>
inline bool  path_translator_base::CallInfo::CxBuildPath(T* p, const M& module, const char* currdir, const T*& arg, F build_path, bool bForce)
{
    // We always want to build an absolute translated path, even if the game only requested a relative one.
    // Two reasons for this:
    // 1. We have to take care when CLEO is trying to open a new custom script, it will try to do so
    //    from [chdir("CLEO")], so using an absolute path helps us avoid "undoing" it.
    // 2. For some data files (like main.scm), the game does a [chdir("data")] ([chdir("data\scripts")] in San Andreas)
    //    and loads the file then. Using an absolute path, we don't need to care about this.
    
    // Build the path
    if(auto* path = build_path(p, module.translationPath.c_str(), currdir, arg))
    {
        // Check if path "prefix + currdir + arg" exists, if yes, signalyze it
        if(bForce || IsPath(path))
        {
            arg = path;
            return true;
        }

    }
    
    return false;
}


/*
 *  If @arg is a path inside the CLEO folder, returns the part after the folder
 *  (e.g. "<game>\scripts\cleo\foo\bar.ini" gives "foo\bar.ini"), otherwise returns an empty string
 */
template<class T>
inline std::basic_string<T> path_translator_base::CallInfo::GetPathInsideCleoFolder(const T* arg)
{
    const std::basic_string<T> absolute = IsAbsolutePath(arg)? std::basic_string<T>(arg)
                                                            : std::basic_string<T>(GetGamePathFor(arg)) + arg;
    const T* const inside = GetPathRelativeTo(absolute, std::basic_string<T>(GetCleoFolderFor(arg)));
    return inside? std::basic_string<T>(inside) : std::basic_string<T>();
}


// Helper for proper GetCurrentDir
template<class T>
inline bool  path_translator_base::CallInfo::GetCurrentDir(const T*& arg, char type, const char*& currdir, char buffer[MAX_PATH])
{
    bool bCheckModules = false;

    if(this->bAbsolutePath) // This argument is an absolute path?
    {
        // Get current directory assuming argument is the fullpath
        const T* relative = GetCurrentDir(arg, GetGamePathFor(arg), -1);

        // If could get the currdir, set up some stuff and go ahead on the translation
        // For SetDir, if currdir is empty, that means it should chdir into base dir, so don't touch it
        if(relative && (!bSetDir || relative[0] != 0))
        {
            arg = relative;
            currdir = 0;
            bCheckModules = true;
        }
    }
    else
    {
        // Get current directory relative to the game path
        currdir = GetCurrentDir(buffer, MAX_PATH);
        bCheckModules = currdir != 0;
    }
    return bCheckModules;
}






/*
 * 
 *  Really specific path translators
 * 
 */


template<class T, class F>      // Used when the caller module is CLEO.asi
inline void path_translator_base::CallInfo::TranslatePathForCleo(const T*& arg, char type, F build_path)
{
    return TranslatePathForMainExecutable(arg, type, build_path);
}

template<class T, class F>      // Used when the caller module is the main game executable
inline void path_translator_base::CallInfo::TranslatePathForMainExecutable(const T*& arg, char type, F build_path)
{
    const int path_size = MAX_PATH * sizeof(T);
    char buffer[MAX_PATH];
    const char* currdir;

    // If the argument type is a INPUT THAT EXISTS, check if it exists on base path...
    // ...if not, try on the ASI paths or cleo paths
    if(type == AR_PATH_INE && !IsPath(arg))
    {
        // Remember the original path so it can be restored if no mod wants it.
        const T* const originalArg = arg;

        bool bCheckModules = GetCurrentDir(arg, type, currdir, buffer);

        // Check if currdir is alright
        if(bCheckModules)
        {
            bool bSet = false;
            T* p = AllocPath(path_size);

            // Try to translate for ASI files
            auto CheckASI = [&]()
            {
                // Iterate on each asi module trying to find a file in it's path
                if(!bSet)
                {
                    for(auto& module : plugin_ptr->cast<ThePlugin>().asiList)
                    {
                        if(!module.bIsMainExecutable && !module.bIsMainCleo)
                        {
                            if(bSet = CxBuildPath(p, module, currdir, arg, build_path, false))
                                break;
                        }
                    }
                }
            };
            
            // Try to translate for cleo scripts
            auto CheckCleoScripts = [&]()
            {
                // Iterate on each cleo script trying to find a file in it's path
                if(!bSet)
                {
                    for(auto& script : plugin_ptr->cast<ThePlugin>().csList)
                    {
                        if(bSet = CxBuildPath(p, script, currdir, arg, build_path, false))
                            break;
                    }
                }
            };
            
            auto CheckCleoFolder = [&]()
            {
                auto& cleoDir = plugin_ptr->cast<ThePlugin>().cleoFolder;

                if(!bSet && !cleoDir.empty())
                {
                    struct PathBase { std::string translationPath; } cleo;
                    cleo.translationPath = cleoDir;
                    bSet = CxBuildPath(p, cleo, currdir, arg, build_path, false);
                }
            };

            // Run the tries by priority based on what is the caller
            if(asi->bIsCleo)
            {
                // Cleo scripts first
                CheckCleoScripts();
                CheckASI();

                // File operations worked only by accident in some legacy CLEO scripts, 
                // because modloader added CLEO folder containing .cleo plugins to search path. 
                // As CLEO5 moved them to cleo_plugins, we need to keep
                // searching there to preserve backward compatibility.
                // https://github.com/cleolibrary/CLEO5/issues/589
                if(plugin_ptr->cast<ThePlugin>().IsCLEO5())
                    CheckCleoFolder();

                // CLEO folder is  not necessarily in the game root anymore, so we strip "<cleo folder>"
                // from path and probe the rest relative to "cleo" folder inside the mod folder.
                if(!bSet && plugin_ptr->cast<ThePlugin>().IsCLEO5())
                {
                    const std::basic_string<T> cleoRelative = GetPathInsideCleoFolder(originalArg);

                    if(!cleoRelative.empty())
                    {
                        arg     = cleoRelative.c_str();
                        currdir = "cleo";

                        CheckCleoScripts();
                        CheckASI();
                    }
                }
            }
            else
            {
                // ASI first
                CheckASI();
                CheckCleoScripts();
            }

            // Nothing wanted to translate this path, so put the original absolute path back.
            // Leaving it relative makes the Win32 profile APIs resolve it against the Windows directory
            if(!bSet) arg = originalArg;
        }
    }
}

template<class T, class F>      // Used when the caller module is any other asi
inline void path_translator_base::CallInfo::TranslatePathForASI(const T*& arg, char type, F build_path)
{
    const int path_size = MAX_PATH * sizeof(T);
    char buffer[MAX_PATH];
    const char* currdir = 0;
    bool bDoTranslation = false;
    
    //
    // Translate path for ASI files in the following manner "$ASI_PATH/$CWD/$ARGUMENT"
    //
    
    // If absolute path only continue the translation if it doesn't exist
    if(this->bAbsolutePath)
    {
        if(type == AR_PATH_INE && !IsPath(arg))
            bDoTranslation = true;
    }
    else
    {
        // If relative, only translate if we're NOT in the process of loading modules,
        // as we're already chdir'd to inside the mod directory otherwise.
        bDoTranslation = !plugin_ptr->cast<ThePlugin>().bLoadingModulesNow;
    }
    
    //----
    if(bDoTranslation)
    {
        // Check if working directory is near the game base directory and then get that working directory
        if(GetCurrentDir(arg, type, currdir, buffer))
        {
            // Build the hacked path
            CxBuildPath((T*)(AllocPath(path_size)), *asi, currdir, arg, build_path, true);
        }
    }
    
}

#endif