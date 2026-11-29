local assets = {}

local root_dir = _MAIN_SCRIPT_DIR or _WORKING_DIR or '.'
local cache_dir = path.join(root_dir, 'TempestCache')

local function download_if_missing(url, filename)
    if os.isfile(filename) then
        return false
    end

    print('Saving ' .. url .. ' to ' .. filename)
    local _, response = http.download(url, filename)
    if response ~= 200 then
        print('Response: ' .. tostring(response) .. ' for ' .. url)
        os.remove(filename)
        return false
    end
    return true
end

local function set_extracted_permissions(dest_dir)
    local files = os.matchfiles(path.join(dest_dir, '**'))
    for _, file in ipairs(files) do
        if os.isfile(file) then
            local is_exec = file:endswith('.exe') or file:endswith('.dll') or file:find('bin/')
            os.chmod(file, is_exec and '755' or '644')
        end
    end
end

local function fetch_archive(url, archive_name, dest_dir)
    local archive_path = path.join(cache_dir, archive_name)
    if download_if_missing(url, archive_path) then
        zip.extract(archive_path, dest_dir)
        set_extracted_permissions(dest_dir)
    end
end

local slang_dir = path.join(root_dir, 'dependencies/slang')
local aftermath_dir = path.join(root_dir, 'dependencies/aftermath')
local polyhaven_dir = path.join(root_dir, 'vendor/polyhaven')

assets.slang = {
    directory = slang_dir,
    compiler = (function()
        local target = os.target()
        if target == 'windows' then
            return path.join(slang_dir, 'bin/slangc.exe')
        elseif target == 'linux' then
            return path.join(slang_dir, 'bin/slangc')
        end
        print('Unsupported target: ' .. target)
        return nil
    end)(),
}

assets.aftermath = {
    directory = aftermath_dir,
}

assets.polyhaven = {
    directory = polyhaven_dir,
    hdri = {
        'autumn_field_puresky',
    },
}

local slang_archives = {
    windows = {
        file = 'slang-2026.1-win64.zip',
        url = 'https://github.com/shader-slang/slang/releases/download/v2026.1/slang-2026.1-windows-x86_64.zip',
    },
    linux = {
        file = 'slang-2026.1-linux-64.zip',
        url = 'https://github.com/shader-slang/slang/releases/download/v2026.1/slang-2026.1-linux-x86_64.zip',
    },
}

local function fetch_slang()
    local spec = slang_archives[os.target()]
    if spec then
        fetch_archive(spec.url, spec.file, slang_dir)
    end
end

local function fetch_aftermath()
    if not _OPTIONS['enable-aftermath'] then
        return
    end

    if os.target() ~= 'windows' then
        premake.error('Unsupported target for aftermath: ' .. os.target())
    end

    fetch_archive(
        'https://developer.nvidia.com/downloads/assets/tools/secure/nsight-aftermath-sdk/2025_1_0/windows/NVIDIA_Nsight_Aftermath_SDK_2025.1.0.25009.zip',
        'NVIDIA_Nsight_Aftermath_SDK_2025.1.0.25009.zip',
        aftermath_dir
    )
end

local function fetch_polyhaven()
    if not os.isdir(polyhaven_dir) then
        os.mkdir(polyhaven_dir)
    end

    local gitignore_path = path.join(polyhaven_dir, '.gitignore')
    if not os.isfile(gitignore_path) then
        io.writefile(gitignore_path, '# Ignore all files\n*\n')
    end

    local hdri_dir = path.join(polyhaven_dir, 'hdri')
    if not os.isdir(hdri_dir) then
        os.mkdir(hdri_dir)
    end

    for _, hdri_name in ipairs(assets.polyhaven.hdri) do
        local slug = hdri_name:lower():gsub(' ', '_')
        local url = 'https://dl.polyhaven.org/file/ph-assets/HDRIs/exr/4k/' .. slug .. '_4k.exr'
        download_if_missing(url, path.join(hdri_dir, slug .. '.exr'))
    end
end

newaction {
    trigger = 'fetch-assets',
    description = 'Fetch binary SDKs and runtime assets',
    execute = function()
        if not os.isdir(cache_dir) then
            os.mkdir(cache_dir)
        end
        fetch_slang()
        fetch_aftermath()
        fetch_polyhaven()
    end,
}

newaction {
    trigger = 'clean-assets',
    description = 'Clean up fetched binary SDKs and runtime assets',
    execute = function()
        if os.isdir(cache_dir) then
            os.rmdir(cache_dir)
        end

        for _, entry in pairs(assets) do
            if type(entry) == 'table' and entry.directory and os.isdir(entry.directory) then
                print('Removing ' .. entry.directory)
                local ok, msg = os.rmdir(entry.directory)
                if not ok then
                    print('Failed to remove ' .. entry.directory .. ': ' .. tostring(msg))
                end
            end
        end
    end,
}

return assets
