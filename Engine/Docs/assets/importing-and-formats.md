# 资产导入与许可

本文说明 CPU 侧资产加载器 ([`ImageData`](../../Source/Runtime/Texture/ImageData.h), [`MeshData`](../../Source/Runtime/Mesh/MeshData.h), [`ShaderLibrary`](../../Source/Runtime/Shader/ShaderLibrary.h)) 的输入契约, 解码规则以及仓库内源资产的许可证归属. GPU 上传与布局约定见 [图形抽象层 (GAL)](../graphics/graphics-abstraction-layer.md) 与 [渲染管线与 Shader](../graphics/rendering-pipeline.md).

## CPU 加载边界

当前引擎的资产读取完全在 CPU 侧完成, 加载器不创建任何 GPU 资源; 上层通过 GAL 同步上传后即可释放临时 CPU 缓冲. 统一资产缓存, UUID 索引, 导入数据库, 材质资产与热重载服务尚未实现.

- **路径编码**: `ImageData::Load` 与 `MeshData::LoadObj` 接收原生 `std::filesystem::path`, 支持 Windows Unicode 路径. `ShaderLibrary::Load` 接收相对 `Shaders/` 的 `const char*` 路径 (当前示例与测试均使用 ASCII 文件名).
- **失败语义**: 所有加载器在文件缺失, 空文件, 大小越界或读取失败时明确报错, 不将零填充或截断数据交给底层解析器.

## 图像加载 (`ImageData`)

`ImageData::Load` 位于 `Runtime/Texture/`:

- 先将编码文件读入内存 (要求非空且 `<= INT_MAX` 字节), 再通过 `stb_image` 内存接口解码为紧密排列的 **RGBA8** 像素, 首行位于图像顶部, 缺失 Alpha 通道时自动补 `255`.
- 解码失败抛出异常, 底层分配由 RAII 自动释放.
- `ImageData` 不携带 GAL 像素格式也不做 gamma 转换; 调用方按资产用途在创建 `GALTexture` 时指定 `sRGB` (颜色贴图) 或 `UNorm` (数据贴图).

## OBJ 网格加载 (`MeshData`)

`MeshData::LoadObj` 位于 `Runtime/Mesh/`:

- 读取完整文件字符串 (非空且 `<= INT_MAX` 字节) 后经 `tinyobjloader` 解析, 返回拥有 `vertices` (`MeshVertex`) 与 `UInt32` `indices` 的值对象. 不解析 `mtllib` 外部文件, 不导入材质; 非致命解析警告写入 `Log`.
- **几何处理**: 所有 shape 的三角形合并为单一网格, 保留原始绕序与坐标 (不居中或缩放). 多边形由解析器三角化 (不承诺修复自交或退化面), 点与线被忽略, 最终无三角形时失败.
- **属性与 UV**: 每个三角形角点必须具备合法的位置与 UV 索引且数值有限. 导入时自动将 UV 翻转为 `(u, 1 - v)` 以匹配顶部首行图像布局 (Shader 不再二次翻转). 顶点色固定为白色 `(1, 1, 1)`, 忽略法线与平滑组.
- **精确去重**: 按最终输出 `MeshVertex` 字段精确相等去重 (不做 epsilon 焊接, `-0.0f` 与 `+0.0f` 视为相等, 同位置不同 UV 保留接缝), 输出顺序按首次出现顺序稳定排列, 顶点与索引数量受 `UInt32` 范围与容器容量约束.

## SPIR-V 加载 (`ShaderLibrary`)

`ShaderLibrary` 位于 `Runtime/Shader/`:

- `Load(relativePath)` 从可执行文件同级 `Shaders/` 目录读取 `.spv` 二进制文件, 拒绝缺失, 空文件, 非 4 字节对齐或超范围文件, 打开/定长/读取失败返回 `false`. 对同一路径再次成功加载会替换原有字节码.
- `GetSpirv(relativePath)` 返回库拥有的 `const std::vector<uint32_t>&` (请求未加载路径抛异常). 引用有效至 `ShaderLibrary` 销毁; 同路径重载会使旧的 `data()` 指针, `span` 与元素指针失效.

## 源资产与第三方许可

源资产存放于 [`Engine/Assets/`](../../Assets/), 构建阶段按内容变化 (`copy_if_different`) 部署至可执行文件旁, 无需触发重新链接:

- **共享示例资产** ([`Engine/CMake/Assets.cmake`](../../CMake/Assets.cmake)): `VikingRoom.obj`, `VikingRoom.png`, `VikingRoom.LICENSE.txt`, 运行时与编辑器 SPIR-V Shader, 以及从 vcpkg 复制的 ImGui / ImGuizmo 许可证 (`Licenses/`).
- **测试专用资产** ([`Engine/Tests/CMakeLists.txt`](../../Tests/CMakeLists.txt)): `Checker.png` (仓库自有测试图) 与测试探针 Shader (`TextureProbe.spv`, `ColorProbe.spv`).

`VikingRoom` 模型与纹理由 nigelgoh 创作 (采用 Vulkan Tutorial 分发版本), 遵循 **CC BY 4.0** 许可, 独立于引擎代码的 MIT License. 完整来源, 修改说明与许可条款以 [`VikingRoom.LICENSE.txt`](../../Assets/Models/VikingRoom.LICENSE.txt) 为准, 分发模型时必须附带该许可文件.
