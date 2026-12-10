"""Execute the actual ported SPIR-V on Vulkan and compare against a CPU oracle.

Exercises all eight compare functions, masked references, packed blocks,
nonzero source/destination offsets, and all supported destination endian modes.
Requires the local test-only Python vulkan package.
"""
from pathlib import Path
import random
import re
import struct
import vulkan as v

root = Path(__file__).resolve().parents[2]
header = (root / 'deps/rexglue-sdk/src/gpu/xenos/shaders/vulkan_spirv/resolve_dxt3aas1111_cs.h').read_text()
words = re.findall(r'0x[0-9a-fA-F]+', header[header.index('const uint32_t resolve_dxt3aas1111_cs[]'):])
code = struct.pack('<' + 'I' * len(words), *(int(w,16) for w in words))
instance = v.vkCreateInstance(v.VkInstanceCreateInfo(pApplicationInfo=v.VkApplicationInfo(
    pApplicationName='JD2015 resolve verification', apiVersion=v.VK_MAKE_VERSION(1,2,0))), None)
physical = v.vkEnumeratePhysicalDevices(instance)[0]
props = v.vkGetPhysicalDeviceProperties(physical)
families = v.vkGetPhysicalDeviceQueueFamilyProperties(physical)
family = next(i for i,p in enumerate(families) if p.queueFlags & v.VK_QUEUE_COMPUTE_BIT)
device = v.vkCreateDevice(physical, v.VkDeviceCreateInfo(pQueueCreateInfos=[
    v.VkDeviceQueueCreateInfo(queueFamilyIndex=family,queueCount=1,pQueuePriorities=[1.0])]), None)
queue = v.vkGetDeviceQueue(device,family,0)
memory_props = v.vkGetPhysicalDeviceMemoryProperties(physical)
buffers = []
memories = []
mapped = []
size = 65536
for i in range(2):
    buffer = v.vkCreateBuffer(device,v.VkBufferCreateInfo(size=size,usage=v.VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        sharingMode=v.VK_SHARING_MODE_EXCLUSIVE),None)
    req = v.vkGetBufferMemoryRequirements(device,buffer)
    flags = v.VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | v.VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    kind = next(i for i in range(memory_props.memoryTypeCount) if req.memoryTypeBits & (1<<i)
        and memory_props.memoryTypes[i].propertyFlags & flags == flags)
    memory = v.vkAllocateMemory(device,v.VkMemoryAllocateInfo(allocationSize=req.size,memoryTypeIndex=kind),None)
    v.vkBindBufferMemory(device,buffer,memory,0)
    mapped.append(v.vkMapMemory(device,memory,0,size,0))
    buffers.append(buffer);memories.append(memory)
layout = v.vkCreateDescriptorSetLayout(device,v.VkDescriptorSetLayoutCreateInfo(pBindings=[
    v.VkDescriptorSetLayoutBinding(binding=0,descriptorType=v.VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        descriptorCount=1,stageFlags=v.VK_SHADER_STAGE_COMPUTE_BIT)]),None)
pipeline_layout = v.vkCreatePipelineLayout(device,v.VkPipelineLayoutCreateInfo(pSetLayouts=[layout,layout],
    pPushConstantRanges=[v.VkPushConstantRange(stageFlags=v.VK_SHADER_STAGE_COMPUTE_BIT,offset=0,size=32)]),None)
shader = v.vkCreateShaderModule(device,v.VkShaderModuleCreateInfo(codeSize=len(code),pCode=code),None)
pipeline = v.vkCreateComputePipelines(device,v.VK_NULL_HANDLE,1,[v.VkComputePipelineCreateInfo(
    stage=v.VkPipelineShaderStageCreateInfo(stage=v.VK_SHADER_STAGE_COMPUTE_BIT,module=shader,pName='main'),
    layout=pipeline_layout)],None)[0]
pool = v.vkCreateDescriptorPool(device,v.VkDescriptorPoolCreateInfo(maxSets=2,pPoolSizes=[
    v.VkDescriptorPoolSize(type=v.VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,descriptorCount=2)]),None)
sets = v.vkAllocateDescriptorSets(device,v.VkDescriptorSetAllocateInfo(descriptorPool=pool,pSetLayouts=[layout,layout]))
v.vkUpdateDescriptorSets(device,2,[v.VkWriteDescriptorSet(dstSet=sets[i],dstBinding=0,descriptorCount=1,
    descriptorType=v.VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,pBufferInfo=[v.VkDescriptorBufferInfo(
        buffer=buffers[i],offset=0,range=size)]) for i in range(2)],0,None)
command_pool = v.vkCreateCommandPool(device,v.VkCommandPoolCreateInfo(queueFamilyIndex=family,
    flags=v.VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT),None)
command = v.vkAllocateCommandBuffers(device,v.VkCommandBufferAllocateInfo(commandPool=command_pool,
    level=v.VK_COMMAND_BUFFER_LEVEL_PRIMARY,commandBufferCount=1))[0]

def tiled(x,y,pitch,log_bpp):
    # Independent CPU implementation of the Xenos 2D tiled address equation.
    macro = ((x>>5)+(y>>5)*(pitch>>5)) << (log_bpp+7)
    micro = ((x&7)+((y&6)<<2)) << log_bpp
    offset = macro + ((micro & ~15)<<1) + (micro&15) + ((y&8)<<(3+log_bpp)) + ((y&1)<<4)
    return ((offset & ~511)<<3) + ((offset & 448)<<2) + (offset & 63) + ((y&16)<<7) + (((((y&8)>>2)+(x>>3))&3)<<6)

def swap64(data,mode):
    # mode 0 none,1 byte in word,2 byte in dword,3 words in dword,
    # 4 bytes in qword. Mode 5 has no operation for a 64-bit block.
    if mode in (0,5):return data
    groups={1:2,2:4,4:8}
    if mode in groups:
        n=groups[mode];return b''.join(data[i:i+n][::-1] for i in range(0,len(data),n))
    if mode==3:return b''.join(data[i+2:i+4]+data[i:i+2] for i in range(0,len(data),4))
    raise AssertionError(mode)

rng = random.Random(2015)
checked=0
for case in range(48):
    func=sum(((case+i*3)%8)<<(i*4) for i in range(4))
    ref=rng.getrandbits(32);mask=rng.getrandbits(32) if case%3 else 0xFFFFFFFF
    # 16x8 rectangle within an 80-sample EDRAM tile.
    ox=8 if case&1 else 0;oy=8 if case&2 else 0
    dx=8 if case&4 else 0;dy=8 if case&8 else 0
    source=bytearray(size);expected=bytearray(b'\xA5'*size)
    pixels={}
    for y in range(8):
        for x in range(16):
            pixel=rng.getrandbits(32);pixels[x,y]=pixel
            address=((y+oy)*80+x+ox)*4
            struct.pack_into('<I',source,address,pixel)
    mode=case%6
    for by in range(2):
        for bx in range(0,4,2):
            blocks=[]
            for b in range(2):
                packed=0
                for y in range(4):
                    for x in range(4):
                        pixel=pixels[(bx+b)*4+x,by*4+y];nibble=0
                        for channel in range(4):
                            m=(mask>>(8*channel))&255
                            a=(ref>>(8*channel))&m;c=(pixel>>(8*channel))&m
                            relation=1 if a<c else 2 if a==c else 4
                            nibble |= bool((func>>(4*channel))&relation)<<channel
                        packed |= nibble<<(4*(y*4+x))
                blocks.append(packed)
            at=4096+tiled(bx+dx//4,by+dy//4,32,3)
            expected[at:at+16]=swap64(struct.pack('<QQ',*blocks),mode)
    mapped[0][:]=source;mapped[1][:]=b'\xA5'*size
    constants=struct.pack('<8I',1,(ox//8)|((oy//8)<<4)|(2<<5)|(1<<16)|(1<<19),
        mode|(61<<7),1|((dx//8)<<20)|((dy//8)<<24),4096,func,ref,mask)
    v.vkResetCommandBuffer(command,0)
    v.vkBeginCommandBuffer(command,v.VkCommandBufferBeginInfo())
    v.vkCmdBindPipeline(command,v.VK_PIPELINE_BIND_POINT_COMPUTE,pipeline)
    v.vkCmdBindDescriptorSets(command,v.VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_layout,0,2,sets,0,None)
    v.vkCmdPushConstants(command,pipeline_layout,v.VK_SHADER_STAGE_COMPUTE_BIT,0,32,v.ffi.from_buffer(constants))
    v.vkCmdDispatch(command,1,1,1)
    v.vkEndCommandBuffer(command)
    v.vkQueueSubmit(queue,1,[v.VkSubmitInfo(pCommandBuffers=[command])],v.VK_NULL_HANDLE)
    v.vkQueueWaitIdle(queue)
    actual=bytes(mapped[1])
    if actual!=expected:
        diff=next(i for i in range(size) if actual[i]!=expected[i])
        raise AssertionError(f'case {case}, endian {mode}: byte {diff}: GPU {actual[diff]:02x}, CPU {expected[diff]:02x}')
    checked+=128
print(f'PASS: actual SPIR-V on {props.deviceName}; 48 dispatches, {checked} pixels; all compare functions, masks, offsets and endian modes.')
v.vkDeviceWaitIdle(device)
v.vkDestroyCommandPool(device,command_pool,None)
v.vkDestroyDescriptorPool(device,pool,None)
v.vkDestroyPipeline(device,pipeline,None)
v.vkDestroyShaderModule(device,shader,None)
v.vkDestroyPipelineLayout(device,pipeline_layout,None)
v.vkDestroyDescriptorSetLayout(device,layout,None)
for buffer,memory in zip(buffers,memories):
    v.vkUnmapMemory(device,memory);v.vkDestroyBuffer(device,buffer,None);v.vkFreeMemory(device,memory,None)
v.vkDestroyDevice(device,None);v.vkDestroyInstance(instance,None)
