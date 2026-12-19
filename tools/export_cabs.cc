// One-way export of the default external cab pack. Edit the OBJ,
// MTL and cab.tab in a separate pack freely, without running this utility.
#include "../src/graphics3d/cab_pack.h"
#include "../src/graphics3d/cab_interior.h"
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>

using namespace s3d;
namespace fs = std::filesystem;
using Triple = std::array<float,3>;

static void writeMesh(const fs::path &dir, const std::string &name, const Mesh &mesh) {
    std::ofstream obj(dir/(name+".obj")), mtl(dir/(name+".mtl"));
    obj.exceptions(std::ios::badbit | std::ios::failbit);
    mtl.exceptions(std::ios::badbit | std::ios::failbit);
    obj << std::setprecision(8) << "# metres, +Y up, -Z forward\nmtllib " << name << ".mtl\n";
    mtl << std::setprecision(8);
    std::map<Triple, size_t> pos, norm;
    std::map<std::array<float,6>, size_t> materials;
    auto index = [&](auto &table, const char *tag, Vec3 p) {
        auto [it,fresh] = table.emplace(Triple{p.x,p.y,p.z}, table.size()+1);
        if (fresh) obj << tag << ' ' << p.x << ' ' << p.y << ' ' << p.z << '\n';
        return it->second;
    };
    for (const auto &v : mesh) index(pos,"v",v.p);
    for (const auto &v : mesh) index(norm,"vn",v.n);
    size_t prev = 0;
    for (size_t i=0; i<mesh.size(); i+=3) {
        const auto &v = mesh[i];
        auto [it,fresh] = materials.emplace(std::array<float,6>{v.mat.x,v.mat.y,v.mat.z,
                                                               v.c.x,v.c.y,v.c.z},materials.size()+1);
        if (fresh) {
            int k = int(v.mat.z);
            const char *surface = k>=Vinyl ? pak::cabFinishes[k-Vinyl] :
                                  k==Emissive ? "emissive" : k==Metal ? "metal" : "plain";
            mtl << "newmtl m" << it->second << "\nKd " << v.c.x << ' ' << v.c.y << ' ' << v.c.z
                << "\nPr " << v.mat.x << "\nPm " << v.mat.y << "\ns3d_surface " << surface << "\n\n";
        }
        if (prev != it->second) obj << "usemtl m" << (prev = it->second) << '\n';
        obj << "f";
        for (size_t j=i; j<i+3; ++j)
            obj << ' ' << index(pos,"v",mesh[j].p) << "//" << index(norm,"vn",mesh[j].n);
        obj << '\n';
    }
    std::cout << name << ": " << mesh.size()/3 << " triangles" << std::endl;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    fs::path dir = fs::u8path(argv[1]);
    fs::create_directories(dir);
    for (auto kind : {CabKind::Rail,CabKind::Road,CabKind::Aircraft,CabKind::Ship}) {
        const std::string name = pak::cabNames[int(kind)];
        Mesh shell, panel;
        cabShell(shell,kind);
        cab_detail::dashboard(panel,kind);
        cabControls(panel,kind);
        cabInstruments(panel,kind,0,0,0,false);
        writeMesh(dir,name,shell);
        writeMesh(dir,name+"-panel",panel);
    }
}
