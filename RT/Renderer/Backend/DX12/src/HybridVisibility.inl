static void DumpHybridFailure() {
    FILE* f=std::fopen("renderer-gpu-fault.log","a"); if(!f) return;
    std::fprintf(f,"Device reason %08X\n",static_cast<unsigned>(g_d3d.device->GetDeviceRemovedReason()));
    ID3D12InfoQueue* info=nullptr;
    if(SUCCEEDED(g_d3d.device->QueryInterface(IID_PPV_ARGS(&info)))) {
        const UINT64 count=info->GetNumStoredMessages();
        for(UINT64 i=count>50 ? count-50 : 0;i<count;++i) {
            SIZE_T size=0;info->GetMessage(i,nullptr,&size);
            std::vector<unsigned char> bytes(size);
            auto* message=reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
            if(SUCCEEDED(info->GetMessage(i,message,&size))) std::fprintf(f,"Validation %u: %s\n",message->ID,message->pDescription);
        }
        info->Release();
    }
    ID3D12DeviceRemovedExtendedData1* dred=nullptr;
    if(SUCCEEDED(g_d3d.device->QueryInterface(IID_PPV_ARGS(&dred)))) {
        D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT1 out={};
        if(SUCCEEDED(dred->GetAutoBreadcrumbsOutput1(&out))) {
            for(auto* node=out.pHeadAutoBreadcrumbNode;node;node=node->pNext) {
                UINT last=node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0;
                std::fprintf(f,"List %s: %u/%u\n",node->pCommandListDebugNameA ? node->pCommandListDebugNameA : "unnamed",last,node->BreadcrumbCount);
                for(UINT i=last>3 ? last-3 : 0;i<node->BreadcrumbCount && i<last+4;++i) std::fprintf(f,"  op %u = %u\n",i,node->pCommandHistory[i]);
            }
        }
        D3D12_DRED_PAGE_FAULT_OUTPUT1 page={};
        if(SUCCEEDED(dred->GetPageFaultAllocationOutput1(&page))) {
            std::fprintf(f,"Page fault VA %llX\n",page.PageFaultVA);
            for(auto* n=page.pHeadExistingAllocationNode;n;n=n->pNext) std::fprintf(f,"Existing allocation %s\n",n->ObjectNameA ? n->ObjectNameA : "unnamed");
            for(auto* n=page.pHeadRecentFreedAllocationNode;n;n=n->pNext) std::fprintf(f,"Freed allocation %s\n",n->ObjectNameA ? n->ObjectNameA : "unnamed");
        }
        dred->Release();
    }
    std::fclose(f);
}
// Included inside RenderBackend.cpp's private namespace, after CompileShader.
struct HybridVisibilityState {
    ID3D12PipelineState* pipeline[2][2]={}; // cockpit/world x winding
    ID3D12Resource* depth=nullptr;
    DescriptorAllocation rtv={},dsv={};
    uint32_t width=0,height=0;
};
HybridVisibilityState hybridState;
void HybridVisibilityShutdown() {
    for(auto& layer:hybridState.pipeline) for(auto& pipeline:layer) SafeRelease(pipeline);
    if(hybridState.depth) RT_RELEASE_RESOURCE(hybridState.depth);
    hybridState={};
}
void EnsureHybridVisibility(uint32_t width,uint32_t height) {
    if(!hybridState.pipeline[0][0]) {
        IDxcBlob* vs=CompileShader(L"assets/shaders/hybrid_visibility.hlsl",L"HybridVS",L"vs_6_5");
        IDxcBlob* ps=CompileShader(L"assets/shaders/hybrid_visibility.hlsl",L"HybridPS",L"ps_6_5");
        RT_ASSERT(vs && ps);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc={};
        desc.pRootSignature=g_d3d.global_root_sig;
        desc.VS={vs->GetBufferPointer(),vs->GetBufferSize()};
        desc.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        desc.SampleMask=UINT_MAX; desc.SampleDesc.Count=1;
        desc.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets=1; desc.RTVFormats[0]=DXGI_FORMAT_R32G32_UINT;
        auto& blend=desc.BlendState.RenderTarget[0];
        blend.SrcBlend=D3D12_BLEND_ONE; blend.DestBlend=D3D12_BLEND_ZERO;
        blend.BlendOp=D3D12_BLEND_OP_ADD;
        blend.SrcBlendAlpha=D3D12_BLEND_ONE; blend.DestBlendAlpha=D3D12_BLEND_ZERO;
        blend.BlendOpAlpha=D3D12_BLEND_OP_ADD; blend.LogicOp=D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.DepthStencilState.DepthEnable=TRUE;
        desc.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        desc.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
        desc.DSVFormat=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        desc.DepthStencilState.StencilEnable=TRUE;
        desc.DepthStencilState.StencilReadMask=1;
        desc.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode=D3D12_CULL_MODE_BACK;
        desc.RasterizerState.DepthClipEnable=TRUE;
        for(int layer=0;layer<2;++layer) {
            // Cockpit writes coverage only after alpha/validity passes. World
            // tests that coverage so hidden fragments never retrace portals.
            auto& stencil=desc.DepthStencilState;
            stencil.StencilWriteMask=layer==0 ? 1 : 0;
            stencil.FrontFace.StencilFailOp=D3D12_STENCIL_OP_KEEP;
            stencil.FrontFace.StencilDepthFailOp=D3D12_STENCIL_OP_KEEP;
            stencil.FrontFace.StencilPassOp=layer==0 ? D3D12_STENCIL_OP_REPLACE : D3D12_STENCIL_OP_KEEP;
            stencil.FrontFace.StencilFunc=layer==0 ? D3D12_COMPARISON_FUNC_ALWAYS : D3D12_COMPARISON_FUNC_EQUAL;
            stencil.BackFace=stencil.FrontFace;
            for(int reverse=0;reverse<2;++reverse) {
                desc.RasterizerState.FrontCounterClockwise=reverse ? FALSE : TRUE;
                const HRESULT created=g_d3d.device->CreateGraphicsPipelineState(&desc,IID_PPV_ARGS(&hybridState.pipeline[layer][reverse]));
                if(FAILED(created)) DumpHybridFailure();
                DX_CALL(created);
            }
        }
        vs->Release(); ps->Release();
        hybridState.rtv=g_d3d.rtv.Allocate(1);
        hybridState.dsv=g_d3d.dsv.Allocate(1);
    }
    if(hybridState.width!=width || hybridState.height!=height) {
        g_d3d.command_queue_direct->Flush();
        if(hybridState.depth) RT_RELEASE_RESOURCE(hybridState.depth);
        D3D12_CLEAR_VALUE clear={}; clear.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT; clear.DepthStencil.Depth=1;
        hybridState.depth=RT_CreateTexture(L"DMAX 12 VR visibility depth",DXGI_FORMAT_D32_FLOAT_S8X24_UINT,
            D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL,width,height,D3D12_RESOURCE_STATE_DEPTH_WRITE,1,&clear);
        CreateTextureDSV(hybridState.depth,hybridState.dsv.cpu,DXGI_FORMAT_D32_FLOAT_S8X24_UINT);
        hybridState.width=width; hybridState.height=height;
    }
}
void RasterizeHybridVisibility(CommandList& commands,FrameData* frame,D3D12RenderTargets& rt,uint32_t width,uint32_t height) {
    EnsureHybridVisibility(width,height);
    ID3D12DescriptorHeap* heaps[]={g_d3d.cbv_srv_uav.GetHeap()};
    commands->SetDescriptorHeaps(1,heaps);
    ResourceTransition(commands,rt.visibility_prim,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    const UINT empty[4]={UINT_MAX,UINT_MAX,UINT_MAX,UINT_MAX};
    commands->ClearUnorderedAccessViewUint(frame->descriptors.GetGPUDescriptor(D3D12GlobalDescriptors_UAV_visibility_prim),
        frame->non_shader_descriptors.GetCPUDescriptor(D3D12GlobalDescriptors_UAV_visibility_prim),rt.visibility_prim,empty,0,nullptr);
    UAVBarrier(commands,rt.visibility_prim);
    ResourceTransition(commands,rt.visibility_prim,D3D12_RESOURCE_STATE_RENDER_TARGET);
    CreateTextureRTV(rt.visibility_prim,hybridState.rtv.cpu,DXGI_FORMAT_R32G32_UINT);
    ResourceTransition(commands,hybridState.depth,D3D12_RESOURCE_STATE_DEPTH_WRITE);
    D3D12_VIEWPORT viewport={0,0,static_cast<float>(width),static_cast<float>(height),0,1};
    D3D12_RECT scissor={0,0,static_cast<LONG>(width),static_cast<LONG>(height)};
    commands->RSSetViewports(1,&viewport); commands->RSSetScissorRects(1,&scissor);
    commands->OMSetRenderTargets(1,&hybridState.rtv.cpu,FALSE,&hybridState.dsv.cpu);
    commands->SetGraphicsRootSignature(g_d3d.global_root_sig);
    commands->SetGraphicsRootDescriptorTable(RaytraceRootParameters_MainDescriptorTable,frame->descriptors.gpu);
    commands->SetGraphicsRootDescriptorTable(RaytraceRootParameters_BindlessSRVTable,g_d3d.cbv_srv_uav.GetGPUBase());
    commands->SetGraphicsRootDescriptorTable(RaytraceRootParameters_BindlessTriangleBufferTable,g_d3d.cbv_srv_uav.GetGPUBase());
    commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    auto* instances=frame->instance_data.As<InstanceData>();
    auto* descriptions=frame->instance_descs.As<D3D12_RAYTRACING_INSTANCE_DESC>();
    // Clearing only depth between layers keeps the cockpit in the foreground
    // while preserving world pixels through transparent parts and windows.
    for(int layer=0;layer<2;++layer) {
        const auto clear=layer==0 ? static_cast<D3D12_CLEAR_FLAGS>(D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL) : D3D12_CLEAR_FLAG_DEPTH;
        commands->ClearDepthStencilView(hybridState.dsv.cpu,clear,1,0,0,nullptr);
        commands->OMSetStencilRef(layer==0 ? 1 : 0);
        for(UINT instance=0;instance<g_d3d.tlas_instance_count;++instance) {
            const UINT mask=instances[instance].instance_mask;
            const bool cockpit=(mask & RT_RENDER_MASK_COCKPIT)!=0;
            if(cockpit!=(layer==0) || !(mask & ~RT_RENDER_MASK_PORTALS)) continue;
            const auto& m=instances[instance].object_to_world.e;
            const float determinant=m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])-
                m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0])+m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
            const bool reverse=(descriptions[instance].Flags & D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_FRONT_COUNTERCLOCKWISE)!=0;
            // DXR classifies faces in object space. Rasterization classifies
            // projected winding, so reflected object transforms need a flip.
            const int winding=(reverse!=(determinant>=0)) ? 1 : 0;
            commands->SetPipelineState(hybridState.pipeline[layer][winding]);
            commands->SetGraphicsRoot32BitConstant(RaytraceRootParameters_DenoiseIteration,instance,0);
            commands->DrawInstanced(frame->raster_vertex_counts[instance],1,0,0);
        }
    }
    commands->OMSetRenderTargets(0,nullptr,FALSE,nullptr);
    ResourceTransition(commands,rt.visibility_prim,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
}
