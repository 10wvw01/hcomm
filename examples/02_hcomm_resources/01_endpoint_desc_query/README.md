# 真机查询 Device EndpointDesc

本样例在 Ascend 950 真机上直接验证：

- `HcommEndpointGetDescNum`
- `HcommEndpointGetDescs`
- 可选验证查询结果能否直接传给 `HcommEndpointCreate`

本接口是单 Device 控制面查询，不需要 MPI、RankTable、rootinfo 或 HCCL 通信域。

## 编译

先编译并安装当前 HCOMM 分支的run包：

```bash
cd /path/to/hcomm
source /usr/local/Ascend/cann/set_env.sh
bash build.sh --pkg
bash build_out/cann-hcomm_<version>_linux-<arch>.run --full
source /usr/local/Ascend/cann/set_env.sh
```

安装完成后，`${ASCEND_HOME_PATH}/include/hcomm`和`${ASCEND_HOME_PATH}/lib64`指向CANN大包中当前生效的HCOMM头文件和动态库。

编译样例：

```bash
cd /path/to/hcomm/examples/02_hcomm_resources/01_endpoint_desc_query
make
```

样例默认链接`${ASCEND_HOME_PATH}/lib64/libhcomm.so`。如果不安装run包、希望临时验证源码构建目录，可以显式覆盖：

```bash
export HCOMM_SOURCE_ROOT=/path/to/hcomm
export HCOMM_BUILD_LIB_DIR=${HCOMM_SOURCE_ROOT}/build/_CPack_Packages/makeself_staging/$(uname -m)-linux/lib64
make HCOMM_INCLUDE_DIR=${HCOMM_SOURCE_ROOT}/include HCOMM_LIB_DIR=${HCOMM_BUILD_LIB_DIR}
```

## 确认加载的是run包安装后的库

安装后先确认接口已进入CANN大包：

```bash
nm -D ${ASCEND_HOME_PATH}/lib64/libhcomm.so | grep HcommEndpointGetDesc
```

编译后确认可执行文件实际加载该库：

```bash
ldd ./endpoint_desc_query | grep libhcomm
```

输出路径应为`${ASCEND_HOME_PATH}/lib64/libhcomm.so`，不能是源码`build`目录或其他旧CANN版本目录。

## 运行

只验证查询结果：

```bash
./endpoint_desc_query 0
```

其中`0`是`deviceLogicId`。成功时输出每个 Endpoint 的物理 Device ID、协议、地址类型和地址，最后打印：

```text
ENDPOINT_DESC_REAL_DEVICE_PASS
```

继续验证返回的描述能否创建并销毁 Endpoint：

```bash
./endpoint_desc_query 0 --create
```

也可以使用：

```bash
make test
make test-create
```

## 预期关系

| 协议 | 地址类型 |
| --- | --- |
| UBC_CTP | EID |
| UBG | EID |
| UBoE | IPv4 |

如果 Device 包含 UBoE EID，但 HCCP 的 EID 转 IPv4 能力尚未合入，`HcommEndpointGetDescs` 会返回失败。这种结果表示真实依赖尚未闭环，不是测试程序自身的问题。
