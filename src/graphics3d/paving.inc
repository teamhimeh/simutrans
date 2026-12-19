// Material layers reconstructed from the flat surfaces of this particular
// pak. Each layer has independent mip levels, including transparent pixels.
void loadPaving(const std::filesystem::path &folder) {
    std::ifstream index(folder / "paving.tab");
    std::ifstream pixels(folder / "paving.rgba",std::ios::binary|std::ios::ate);
    if (!index || !pixels) return;
    constexpr int stride=64*64*4;
    const auto bytes=pixels.tellg();
    GLint maxLayers=0;
    glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &maxLayers);
    if (bytes<=0 || bytes%stride || bytes/stride>std::min(maxLayers,1024)) return;
    const int count=int(bytes/stride);
    std::vector<unsigned char> rgba(count*stride);
    pixels.seekg(0);
    if (!pixels.read(reinterpret_cast<char *>(rgba.data()),rgba.size())) return;
    glBindTexture(GL_TEXTURE_2D_ARRAY,pavingTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA8,64,64,count,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    for (auto &entry:wayForms) entry.second.layers.clear();
    std::string name;
    int key,layer;
    while (index >> std::quoted(name) >> key >> layer) {
        auto it=wayForms.find(name);
        if (it!=wayForms.end() && key>=0 && key<32 && layer>=0 && layer<count)
            it->second.layers[key]=layer;
    }
    fprintf(stderr,"pak3d: %d paving layers\n",count);
}
